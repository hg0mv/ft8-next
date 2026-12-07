// SPDX-License-Identifier: GPL-3.0-or-later
#include "RigControl.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <hamlib/rig.h>

#include <algorithm>

Q_DECLARE_METATYPE(RigSettings)

class RigWorker : public QObject {
    Q_OBJECT
public:
    RigWorker()
    {
        poll_.setInterval(1000);
        connect(&poll_, &QTimer::timeout, this, &RigWorker::pollRig);
    }
    ~RigWorker() override { closeRig(); }

public slots:
    void openRig(const RigSettings& s)
    {
        closeRig();
        settings_ = s;
        if (s.model <= 0 && s.pttMethod == "CAT") {
            emit status(false, tr("Nincs rigvezérlés"));
            return;
        }
        // Model 0 with RTS/DTR PTT: use the "dummy" rig so we still get PTT.
        const rig_model_t model = s.model > 0 ? s.model : RIG_MODEL_DUMMY;
        rig_ = rig_init(model);
        if (!rig_) {
            emit status(false, tr("Ismeretlen rig modell: %1").arg(s.model));
            return;
        }
        auto conf = [&](const char* key, const QString& value) {
            if (!value.isEmpty())
                rig_set_conf(rig_, rig_token_lookup(rig_, key), value.toUtf8().constData());
        };
        conf("rig_pathname", s.port);
        if (s.baud > 0)
            conf("serial_speed", QString::number(s.baud));
        const QString ptt = s.pttMethod == "RTS" ? "RTS" : s.pttMethod == "DTR" ? "DTR" : s.pttMethod == "VOX" ? "None" : "RIG";
        conf("ptt_type", ptt);
        if (ptt == "RTS" || ptt == "DTR")
            conf("ptt_pathname", s.pttPort.isEmpty() ? s.port : s.pttPort);

        const int rc = rig_open(rig_);
        if (rc != RIG_OK) {
            const QString err = QString::fromUtf8(rigerror(rc));
            rig_cleanup(rig_);
            rig_ = nullptr;
            emit status(false, tr("Rig megnyitása sikertelen: %1").arg(err));
            return;
        }
        emit status(true, tr("Rig csatlakoztatva"));
        pollRig();
        poll_.start();
    }

    void closeRig()
    {
        poll_.stop();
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
            emit status(true, tr("Frekvencia beállítása sikertelen: %1").arg(QString::fromUtf8(rigerror(rc))));
        rig_set_mode(rig_, RIG_VFO_CURR, RIG_MODE_PKTUSB, RIG_PASSBAND_NOCHANGE);
        pollRig();
    }

    void setPtt(bool on)
    {
        if (!rig_) {
            emit ptt(false);
            return;
        }
        const int rc = rig_set_ptt(rig_, RIG_VFO_CURR, on ? RIG_PTT_ON : RIG_PTT_OFF);
        if (rc != RIG_OK) {
            emit status(true, tr("PTT hiba: %1").arg(QString::fromUtf8(rigerror(rc))));
            if (on) {
                emit ptt(false);
                return;
            }
        }
        emit ptt(on);
    }

signals:
    void status(bool open, const QString& message);
    void frequency(double hz);
    void ptt(bool on);

private slots:
    void pollRig()
    {
        if (!rig_ || settings_.model <= 0)
            return;
        freq_t f = 0;
        const int rc = rig_get_freq(rig_, RIG_VFO_CURR, &f);
        if (rc == RIG_OK) {
            failures_ = 0;
            emit frequency(static_cast<double>(f));
        } else if (++failures_ == 3) {
            emit status(true, tr("A rig nem válaszol: %1").arg(QString::fromUtf8(rigerror(rc))));
        }
    }

private:
    RIG* rig_ = nullptr;
    RigSettings settings_;
    QTimer poll_{this};
    int failures_ = 0;
};

RigControl::RigControl(QObject* parent) : QObject(parent)
{
    qRegisterMetaType<RigSettings>("RigSettings");
    rig_set_debug(RIG_DEBUG_NONE);
    worker_ = new RigWorker;
    worker_->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(this, &RigControl::doOpen, worker_, &RigWorker::openRig);
    connect(this, &RigControl::doClose, worker_, &RigWorker::closeRig);
    connect(this, &RigControl::doSetFrequency, worker_, &RigWorker::setFrequency);
    connect(this, &RigControl::doSetPtt, worker_, &RigWorker::setPtt);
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
