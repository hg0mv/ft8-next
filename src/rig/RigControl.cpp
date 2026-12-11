// SPDX-License-Identifier: GPL-3.0-or-later
#include "RigControl.h"

#include <cerrno>
#include <cmath>
#include <cstring>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <hamlib/rig.h>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>

Q_DECLARE_METATYPE(RigSettings)

namespace {

// Short error text. rigerror() in Hamlib 4.5+ appends its whole debug trace,
// rigerror2() returns only the message.
QString rigError(int rc)
{
#ifdef FT8NEXT_HAVE_RIGERROR2
    const char* e = rigerror2(rc);
#else
    const char* e = rigerror(rc);
#endif
    QString text = QString::fromUtf8(e ? e : "").trimmed();
    const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
    return lines.isEmpty() ? QObject::tr("ismeretlen hiba (%1)").arg(rc) : lines.last().trimmed();
}

// PTT on the RTS or DTR line of a serial port that Hamlib does not manage (no rig model,
// or a separate PTT port), like FreeDV's "Use Serial Port PTT". Hamlib would pull both
// lines low on such a port, which cuts the power of interfaces fed from DTR or RTS.
class SerialPtt {
public:
    ~SerialPtt() { close(); }

    // line: TIOCM_RTS or TIOCM_DTR. other: "ON" keeps the other line high (+V),
    // anything else keeps it low. Returns an empty string on success.
    QString open(const QString& path, int line, const QString& other)
    {
        close();
        fd_ = ::open(QFile::encodeName(path).constData(), O_RDWR | O_NOCTTY | O_NONBLOCK);
        if (fd_ < 0)
            return QString::fromLocal8Bit(strerror(errno));
        line_ = line;
        // The kernel raises both lines on open: drop the PTT line at once, then set the other.
        set(line_, false);
        const int otherLine = line_ == TIOCM_RTS ? TIOCM_DTR : TIOCM_RTS;
        set(otherLine, other == "ON");
        return {};
    }
    bool isOpen() const { return fd_ >= 0; }
    bool setPtt(bool on) { return fd_ >= 0 && set(line_, on); }
    void close()
    {
        if (fd_ < 0)
            return;
        set(line_, false);
        ::close(fd_);
        fd_ = -1;
    }

private:
    bool set(int line, bool high) { return ioctl(fd_, high ? TIOCMBIS : TIOCMBIC, &line) == 0; }
    int fd_ = -1;
    int line_ = TIOCM_RTS;
};

// Same device? /dev/serial/by-id links and /dev/ttyUSB0 name the same port.
bool samePort(const QString& a, const QString& b)
{
    if (a.isEmpty() || b.isEmpty())
        return a == b;
    const QString ca = QFileInfo(a).canonicalFilePath(), cb = QFileInfo(b).canonicalFilePath();
    return a == b || (!ca.isEmpty() && ca == cb);
}

} // namespace

class RigWorker : public QObject {
    Q_OBJECT
public:
    RigWorker()
    {
        poll_.setInterval(1000);
        connect(&poll_, &QTimer::timeout, this, &RigWorker::pollRig);
        meter_.setInterval(250);
        connect(&meter_, &QTimer::timeout, this, &RigWorker::readMeters);
    }
    ~RigWorker() override { closeRig(); }

public slots:
    void openRig(const RigSettings& s)
    {
        closeRig();
        settings_ = s;
        failures_ = 0;
        wrongMode_ = false;
        dataFallback_ = false;
        poll_.setInterval(std::clamp(s.pollMs, 200, 10000));
        if (s.model <= 0 && s.pttMethod == "CAT") {
            emit status(false, tr("Nincs rigvezérlés"));
            return;
        }
        // RTS/DTR PTT without a rig model, or on a port other than the CAT port: switch the
        // line ourselves. With a rig on the same port Hamlib shares its open port instead.
        const bool lineptt = s.pttMethod == "RTS" || s.pttMethod == "DTR";
        ownPtt_ = lineptt && (s.model <= 0 || (!s.pttPort.isEmpty() && !samePort(s.pttPort, s.port)));
        if (ownPtt_) {
            const QString path = s.pttPort.isEmpty() ? s.port : s.pttPort;
            const bool rts = s.pttMethod == "RTS";
            const QString err = path.isEmpty() ? tr("nincs megadva port")
                                               : serialPtt_.open(path, rts ? TIOCM_RTS : TIOCM_DTR,
                                                                 rts ? s.dtrState : s.rtsState);
            if (!err.isEmpty()) {
                emit status(false, tr("A PTT port nem nyitható meg (%1): %2").arg(path, err));
                return;
            }
            if (s.model <= 0) {
                emit status(true, tr("PTT: %1 vonal, %2").arg(s.pttMethod, path));
                return;
            }
        }
        // No rig model with VOX: the "dummy" rig keeps the old behaviour.
        const rig_model_t model = s.model > 0 ? s.model : RIG_MODEL_DUMMY;
        const bool serial = s.model > 0 && s.port.startsWith("/dev/");
        QVector<int> rates;
        if (s.baud > 0 || !serial) {
            rates = {s.baud};
        } else {
            // Automatic speed detection: try the rates the backend supports.
            const rig_caps* caps = rig_get_caps(model);
            for (int r : {4800, 9600, 38400, 19200, 57600, 115200})
                if (!caps || (r >= caps->serial_rate_min && r <= caps->serial_rate_max))
                    rates.push_back(r);
            emit status(false, tr("Rig keresése, sebesség felismerése…"));
        }
        QString lastErr;
        for (int baud : rates) {
            const QString err = tryOpen(model, s, baud, serial, rates.size() > 1);
            if (err.isEmpty()) {
                const QString how = rates.size() > 1 ? tr(" (%1 baud, automatikusan felismerve)").arg(baud) : QString();
                emit status(true, tr("Rig csatlakoztatva") + how);
                setDataMode();
                pollRig();
                poll_.start();
                return;
            }
            lastErr = err;
        }
        serialPtt_.close();
        if (rates.size() > 1)
            emit status(false, tr("A rig nem válaszol egyik sebességen sem (%1). Ellenőrizd a portot, a kábelt és a "
                                  "rádió CAT beállítását.").arg(lastErr));
        else
            emit status(false, serial ? tr("A rig nem válaszol (%1). Ellenőrizd a sebességet (baud), a rádió CAT "
                                           "menüjét (FT-857/897: 020 CAT/LIN/TUN = CAT) és a kábelt.").arg(lastErr)
                                      : tr("Rig megnyitása sikertelen: %1").arg(lastErr));
    }

    // Returns an empty string on success. With verify the rig must answer a frequency read:
    // many serial rigs (e.g. the old Yaesu 5-byte protocol) never acknowledge anything, so
    // rig_open() alone succeeds even with a wrong speed or a dead cable.
    // fastFail drops Hamlib's retries while probing speeds.
    QString tryOpen(rig_model_t model, const RigSettings& s, int baud, bool verify, bool fastFail)
    {
        rig_ = rig_init(model);
        if (!rig_)
            return tr("ismeretlen rig modell: %1").arg(s.model);
        auto conf = [&](const char* key, const QString& value) {
            if (!value.isEmpty())
                rig_set_conf(rig_, rig_token_lookup(rig_, key), value.toUtf8().constData());
        };
        conf("rig_pathname", s.port);
        if (baud > 0)
            conf("serial_speed", QString::number(baud));
        if (fastFail)
            conf("retry", "0");
        if (s.port.startsWith("/dev/")) {
            if (s.dataBits > 0)
                conf("data_bits", QString::number(s.dataBits));
            if (s.stopBits > 0)
                conf("stop_bits", QString::number(s.stopBits));
            conf("serial_parity", s.parity);
            conf("serial_handshake", s.handshake);
            conf("dtr_state", s.dtrState);
            conf("rts_state", s.rtsState);
        }
        if (s.writeDelayMs > 0)
            conf("post_write_delay", QString::number(s.writeDelayMs));
        if (!s.civAddress.isEmpty()) {
            bool ok = false;
            const int addr = s.civAddress.trimmed().remove(QRegularExpression("^(0x|0X)|[hH]$")).toInt(&ok, 16);
            if (ok && addr > 0 && addr < 0x100 && rig_token_lookup(rig_, "civaddr") != RIG_CONF_END)
                conf("civaddr", QString::number(addr));
        }
        const QString ptt = ownPtt_ || s.pttMethod == "VOX" ? "None"
                            : s.pttMethod == "RTS"         ? "RTS"
                            : s.pttMethod == "DTR"         ? "DTR"
                                                           : "RIG";
        conf("ptt_type", ptt);
        if (ptt == "RTS" || ptt == "DTR")
            conf("ptt_pathname", s.port);

        int rc = rig_open(rig_);
        if (rc == RIG_OK && verify) {
            freq_t f = 0;
            rc = rig_get_freq(rig_, RIG_VFO_CURR, &f);
            if (rc == RIG_OK && f <= 0)
                rc = -RIG_EPROTO;
            if (rc != RIG_OK)
                rig_close(rig_);
        }
        if (rc != RIG_OK) {
            const QString err = rigError(rc);
            rig_cleanup(rig_);
            rig_ = nullptr;
            return err;
        }
        return {};
    }

    void closeRig()
    {
        poll_.stop();
        meter_.stop();
        const bool hadPtt = serialPtt_.isOpen();
        serialPtt_.close();
        if (hadPtt && !rig_)
            emit status(false, tr("Rig lezárva"));
        if (rig_) {
            rig_set_ptt(rig_, RIG_VFO_CURR, RIG_PTT_OFF);
            rig_close(rig_);
            rig_cleanup(rig_);
            rig_ = nullptr;
            emit status(false, tr("Rig lezárva"));
        }
    }

    void setFrequency(double hz)
    {
        if (!rig_ || settings_.model <= 0)
            return;
        const int rc = rig_set_freq(rig_, RIG_VFO_CURR, hz);
        if (rc != RIG_OK)
            emit status(true, tr("Frekvencia beállítása sikertelen: %1").arg(rigError(rc)));
        setDataMode();
        pollRig();
    }

    void setPtt(bool on)
    {
        if (serialPtt_.isOpen()) {
            if (!serialPtt_.setPtt(on) && on) {
                emit status(true, tr("PTT hiba: %1").arg(QString::fromLocal8Bit(strerror(errno))));
                emit ptt(false);
                return;
            }
            emit ptt(on);
            return;
        }
        if (!rig_) {
            emit ptt(false);
            return;
        }
        if (settings_.pttMethod == "VOX") {   // the radio keys itself on the audio
            emit ptt(on);
            return;
        }
        const int rc = rig_set_ptt(rig_, RIG_VFO_CURR, on ? RIG_PTT_ON : RIG_PTT_OFF);
        if (rc != RIG_OK) {
            emit status(true, tr("PTT hiba: %1").arg(rigError(rc)));
            if (on) {
                emit ptt(false);
                return;
            }
        }
        emit ptt(on);
    }

    // FT8 needs upper sideband. Prefer the data variant (DATA-U / USB-D), which
    // takes audio from the rear data jack and switches off speech processing.
    void setDataMode()
    {
        if (!rig_ || settings_.model <= 0 || settings_.modeControl == "NONE")
            return;
        if (settings_.modeControl == "USB") {
            rig_set_mode(rig_, RIG_VFO_CURR, RIG_MODE_USB, RIG_PASSBAND_NOCHANGE);
            return;
        }
        if (dataFallback_ || rig_set_mode(rig_, RIG_VFO_CURR, RIG_MODE_PKTUSB, RIG_PASSBAND_NOCHANGE) != RIG_OK) {
            rig_set_mode(rig_, RIG_VFO_CURR, RIG_MODE_USB, RIG_PASSBAND_NOCHANGE);
            return;
        }
        // Some rigs have one "DIG" mode whose sideband comes from a menu (FT-817/857/897:
        // DIG MODE = RTTY-L, PSK31-L, USER-L ...). If the rig did not end up in upper-sideband
        // data, use plain USB from now on instead of fighting the menu on every band change.
        rmode_t mode = RIG_MODE_NONE;
        pbwidth_t width = 0;
        if (rig_get_mode(rig_, RIG_VFO_CURR, &mode, &width) == RIG_OK && mode != RIG_MODE_PKTUSB &&
            mode != RIG_MODE_USB) {
            dataFallback_ = true;
            rig_set_mode(rig_, RIG_VFO_CURR, RIG_MODE_USB, RIG_PASSBAND_NOCHANGE);
            emit status(true, tr("A rádió adat (DIG) üzemmódja nem felső oldalsávos (%1), ezért USB-t használok. "
                                 "FT-817/857/897: a menüben DIG MODE = USER-U, vagy a Beállításokban válaszd az USB-t.")
                                  .arg(QString::fromUtf8(rig_strrmode(mode))));
        }
    }

    void setMetering(bool on)
    {
        if (on) {
            readMeters();
            meter_.start();
        } else {
            meter_.stop();
        }
    }

signals:
    void status(bool open, const QString& message);
    void frequency(double hz);
    void ptt(bool on);
    void meters(const RigMeters& m);

private slots:
    void readMeters()
    {
        RigMeters m;
        if (rig_ && settings_.model > 0) {
            auto read = [&](setting_t level, double& out) {
                if (!rig_has_get_level(rig_, level))
                    return;
                value_t v{};
                if (rig_get_level(rig_, RIG_VFO_CURR, level, &v) == RIG_OK)
                    out = v.f;
            };
            read(RIG_LEVEL_ALC, m.alc);
            read(RIG_LEVEL_RFPOWER_METER, m.power);
            read(RIG_LEVEL_RFPOWER_METER_WATTS, m.watts);
            read(RIG_LEVEL_SWR, m.swr);
            double set = qQNaN();
            read(RIG_LEVEL_RFPOWER, set);
            unsigned int mw = 0;
            if (!std::isnan(set) && lastFreq_ > 0 &&
                rig_power2mW(rig_, &mw, static_cast<float>(set), lastFreq_, lastMode_) == RIG_OK && mw > 0)
                m.setWatts = mw / 1000.0;
        }
        emit meters(m);
    }

    void pollRig()
    {
        if (!rig_ || settings_.model <= 0)
            return;
        freq_t f = 0;
        const int rc = rig_get_freq(rig_, RIG_VFO_CURR, &f);
        if (rc == RIG_OK) {
            if (failures_ >= 3)
                emit status(true, tr("Rig csatlakoztatva"));
            failures_ = 0;
            emit frequency(static_cast<double>(f));
            lastFreq_ = f;
            rmode_t mode = RIG_MODE_NONE;
            pbwidth_t width = 0;
            if (rig_get_mode(rig_, RIG_VFO_CURR, &mode, &width) == RIG_OK) {
                lastMode_ = mode;
                const bool wrong = mode != RIG_MODE_USB && mode != RIG_MODE_PKTUSB;
                if (wrong != wrongMode_) {
                    wrongMode_ = wrong;
                    const QString m = QString::fromUtf8(rig_strrmode(mode));
                    if (wrong)
                        emit status(true, tr("A rádió %1 üzemmódban van – FT8-hoz USB / DATA-U kell!").arg(m));
                    else
                        emit status(true, tr("Rig csatlakoztatva (%1)").arg(m));
                }
            }
        } else if (++failures_ == 3) {
            emit status(false, tr("A rig nem válaszol (%1). Ellenőrizd a portot és a sebességet (baud) a rádió "
                                  "CAT menüjében és a Beállításokban.").arg(rigError(rc)));
        }
    }

private:
    RIG* rig_ = nullptr;
    SerialPtt serialPtt_;
    bool ownPtt_ = false;
    RigSettings settings_;
    QTimer poll_{this};
    QTimer meter_{this};
    int failures_ = 0;
    bool wrongMode_ = false;
    bool dataFallback_ = false;   // the rig's data mode is not USB-based: use USB
    freq_t lastFreq_ = 0;
    rmode_t lastMode_ = RIG_MODE_USB;
};

RigControl::RigControl(QObject* parent) : QObject(parent)
{
    qRegisterMetaType<RigSettings>("RigSettings");
    qRegisterMetaType<RigMeters>("RigMeters");
    rig_set_debug(RIG_DEBUG_NONE);
    worker_ = new RigWorker;
    worker_->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(this, &RigControl::doOpen, worker_, &RigWorker::openRig);
    connect(this, &RigControl::doClose, worker_, &RigWorker::closeRig);
    connect(this, &RigControl::doSetFrequency, worker_, &RigWorker::setFrequency);
    connect(this, &RigControl::doSetPtt, worker_, &RigWorker::setPtt);
    connect(this, &RigControl::doSetMetering, worker_, &RigWorker::setMetering);
    connect(worker_, &RigWorker::meters, this, &RigControl::metersRead);
    connect(worker_, &RigWorker::status, this, [this](bool open, const QString& msg) {
        open_ = open;
        emit statusChanged(open, msg);
    });
    connect(worker_, &RigWorker::frequency, this, [this](double hz) {
        if (hz != freq_) {
            freq_ = hz;
            emit frequencyChanged(hz);
        }
    });
    connect(worker_, &RigWorker::ptt, this, &RigControl::pttChanged);
    thread_.start();
}

RigControl::~RigControl()
{
    QMetaObject::invokeMethod(worker_, "closeRig", Qt::BlockingQueuedConnection);
    thread_.quit();
    thread_.wait();
}

void RigControl::open(const RigSettings& s) { emit doOpen(s); }
void RigControl::close() { emit doClose(); }
void RigControl::setFrequency(double hz) { emit doSetFrequency(hz); }
void RigControl::setPtt(bool on) { emit doSetPtt(on); }
void RigControl::setMetering(bool on) { emit doSetMetering(on); }

static int collectModel(const rig_caps* caps, void* data)
{
    auto* list = static_cast<QVector<RigModel>*>(data);
    list->push_back({static_cast<int>(caps->rig_model),
                     QString("%1 %2").arg(QString::fromUtf8(caps->mfg_name), QString::fromUtf8(caps->model_name))});
    return 1;
}

QVector<RigModel> RigControl::models()
{
    static QVector<RigModel> cache;
    if (cache.isEmpty()) {
        rig_set_debug(RIG_DEBUG_NONE);
        rig_load_all_backends();
        rig_list_foreach(collectModel, &cache);
        std::sort(cache.begin(), cache.end(), [](const RigModel& a, const RigModel& b) { return a.name < b.name; });
    }
    return cache;
}

QVector<SerialPortInfo> RigControl::serialPorts()
{
    QVector<SerialPortInfo> out;
    QDir byId("/dev/serial/by-id");
    for (const QFileInfo& fi : byId.entryInfoList(QDir::System | QDir::Files | QDir::NoDotAndDotDot)) {
        SerialPortInfo p;
        p.stablePath = fi.absoluteFilePath();
        p.devicePath = fi.symLinkTarget();
        QString label = fi.fileName();
        label.remove(QRegularExpression("^usb-"));
        p.label = QString("%1  (%2)").arg(label, QFileInfo(p.devicePath).fileName());
        out.push_back(p);
    }
    // Ports without a by-id entry (built-in UARTs, Bluetooth, ...)
    QDir dev("/dev");
    for (const QFileInfo& fi : dev.entryInfoList({"ttyUSB*", "ttyACM*", "ttyS[0-3]", "rfcomm*"}, QDir::System)) {
        const QString path = fi.absoluteFilePath();
        const bool covered = std::any_of(out.begin(), out.end(), [&](const SerialPortInfo& p) { return p.devicePath == path; });
        if (!covered)
            out.push_back({path, path, path});
    }
    return out;
}

#include "RigControl.moc"
