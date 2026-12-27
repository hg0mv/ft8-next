// SPDX-License-Identifier: GPL-3.0-or-later
#include "TxLevelWizard.h"

#include "audio/AudioEngine.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {
constexpr int kStepMs = 800;        // one drive level per step
constexpr int kSettleMs = 350;      // ignore meter readings this soon after a change
constexpr int kFirstStepMs = 1500;  // PTT switching and the first CAT round trip
constexpr int kMaxCarrierMs = 45000;

QString fmtDb(double db) { return QString::asprintf("%.1f dB", db); }
} // namespace

TxLevelWizard::TxLevelWizard(AudioEngine* audio, RigControl* rig, double txFreqHz, double currentDb, QWidget* parent)
    : QDialog(parent), audio_(audio), rig_(rig), txFreq_(txFreqHz)
{
    setWindowTitle(tr("TX szint varázsló"));
    setMinimumWidth(520);

    intro_ = new QLabel(tr(
        "<p>A varázsló folyamatos vivőt ad, és lépésenként emeli a hangszintet, közben CAT-on olvassa a rádió "
        "<b>ALC</b> és <b>teljesítmény</b> mérőjét. Ott áll meg, ahol az ALC éppen még nem lép működésbe: "
        "így a jel tiszta marad, és közel a beállított teljesítményt kapod.</p>"
        "<p><b>Előtte:</b></p><ul>"
        "<li>legyen antenna vagy műterhelés a rádión, és a frekvencia legyen szabad (legfeljebb kb. 40 s adás);</li>"
        "<li>a rádión állítsd be a kívánt adóteljesítményt (FT8-hoz általában elég 20–50 W);</li>"
        "<li>a rádió DATA-U (USB) üzemmódban legyen.</li></ul>"
        "<p>Ha a rádió nem adja vissza a mérőit, a <b>Kézi</b> móddal te figyeled az ALC-t a rádió kijelzőjén.</p>"));
    intro_->setWordWrap(true);
    intro_->setTextFormat(Qt::RichText);

    alcBar_ = new QProgressBar;
    alcBar_->setRange(0, 100);
    alcBar_->setFormat("%p %");
    powerBar_ = new QProgressBar;
    powerBar_->setRange(0, 100);
    powerBar_->setTextVisible(false);
    powerLabel_ = new QLabel(QStringLiteral("–"));
    swrLabel_ = new QLabel(QStringLiteral("–"));
    level_ = new QSlider(Qt::Horizontal);
    level_->setRange(-600, 0);
    level_->setValue(static_cast<int>(std::lround(currentDb * 10)));
    levelLabel_ = new QLabel;
    level_->setAccessibleName(tr("TX hangszint"));
    connect(level_, &QSlider::valueChanged, this, [this] {
        updateLevelLabel();
        if (carrier_ && manual_)
            audio_->setPlaybackGain(static_cast<float>(std::pow(10.0, levelDb() / 20.0)));
    });
    updateLevelLabel();

    auto* meters = new QGridLayout;
    meters->addWidget(new QLabel(tr("TX hangszint:")), 0, 0);
    meters->addWidget(level_, 0, 1);
    meters->addWidget(levelLabel_, 0, 2);
    meters->addWidget(new QLabel(tr("ALC:")), 1, 0);
    meters->addWidget(alcBar_, 1, 1, 1, 2);
    meters->addWidget(new QLabel(tr("Teljesítmény:")), 2, 0);
    meters->addWidget(powerBar_, 2, 1);
    meters->addWidget(powerLabel_, 2, 2);
    meters->addWidget(new QLabel(tr("SWR:")), 3, 0);
    meters->addWidget(swrLabel_, 3, 1);
    meters->setColumnStretch(1, 1);

    progress_ = new QProgressBar;
    progress_->setRange(0, 1);
    progress_->setValue(0);
    progress_->setTextVisible(false);
    status_ = new QLabel;
    status_->setWordWrap(true);

    autoBtn_ = new QPushButton(tr("Automatikus beállítás"));
    autoBtn_->setDefault(true);
    manualBtn_ = new QPushButton(tr("Kézi"));
    manualBtn_->setToolTip(tr("Vivő be, a csúszkával állítod, a rádió ALC mérőjét figyeled."));
    stopBtn_ = new QPushButton(tr("Leállítás"));
    stopBtn_->setEnabled(false);
    applyBtn_ = new QPushButton(tr("Alkalmaz"));
    auto* cancel = new QPushButton(tr("Mégse"));
    connect(autoBtn_, &QPushButton::clicked, this, &TxLevelWizard::startAuto);
    connect(manualBtn_, &QPushButton::clicked, this, &TxLevelWizard::startManual);
    connect(stopBtn_, &QPushButton::clicked, this, [this] {
        stopCarrier();
        if (search_ && search_->state() == ft8::TxLevelSearch::State::Running)
            tell(tr("Leállítva."));
    });
    connect(applyBtn_, &QPushButton::clicked, this, [this] {
        stopCarrier();
        accept();
    });
    connect(cancel, &QPushButton::clicked, this, &TxLevelWizard::reject);

    auto* btns = new QHBoxLayout;
    btns->addWidget(autoBtn_);
    btns->addWidget(manualBtn_);
    btns->addWidget(stopBtn_);
    btns->addStretch(1);
    btns->addWidget(applyBtn_);
    btns->addWidget(cancel);

    auto* lay = new QVBoxLayout(this);
    lay->addWidget(intro_);
    lay->addLayout(meters);
    lay->addWidget(progress_);
    lay->addWidget(status_);
    lay->addLayout(btns);

    if (!rig_->isOpen()) {
        autoBtn_->setEnabled(false);
        tell(tr("Nincs CAT kapcsolat a rádióval, ezért csak a kézi beállítás érhető el."));
    }

    stepTimer_.setSingleShot(true);
    connect(&stepTimer_, &QTimer::timeout, this, &TxLevelWizard::step);
    safety_.setSingleShot(true);
    safety_.setInterval(kMaxCarrierMs);
    connect(&safety_, &QTimer::timeout, this, [this] {
        stopCarrier();
        tell(tr("Biztonsági leállítás: %1 s-nál hosszabb vivő.").arg(kMaxCarrierMs / 1000));
    });
    connect(rig_, &RigControl::metersRead, this, &TxLevelWizard::onMeters);
}

TxLevelWizard::~TxLevelWizard() { stopCarrier(); }

// What the dialog says is also passed on to a screen reader.
void TxLevelWizard::tell(const QString& text)
{
    status_->setText(text);
    emit told(text);
}

QString TxLevelWizard::statusMessage() const { return status_->text(); }

void TxLevelWizard::fitLabels()
{
    // Word-wrapped labels report their height for the width the layout first
    // guessed; recompute for the real width so no line is cut off.
    for (QLabel* l : {intro_, status_})
        l->setMinimumHeight(l->heightForWidth(l->width()));
    adjustSize();
}

void TxLevelWizard::showEvent(QShowEvent* e)
{
    QDialog::showEvent(e);
    QTimer::singleShot(0, this, &TxLevelWizard::fitLabels);
}

double TxLevelWizard::levelDb() const { return level_->value() / 10.0; }

void TxLevelWizard::reject()
{
    stopCarrier();
    QDialog::reject();
}

void TxLevelWizard::updateLevelLabel() { levelLabel_->setText(fmtDb(levelDb())); }

void TxLevelWizard::setGain(double db)
{
    {
        QSignalBlocker b(level_);
        level_->setValue(static_cast<int>(std::lround(db * 10)));
    }
    updateLevelLabel();
    audio_->setPlaybackGain(static_cast<float>(std::pow(10.0, db / 20.0)));
}

static std::vector<float> carrier(double freq, int rate)
{
    // Long enough for the whole search; stopped explicitly. Short ramps avoid clicks.
    const int n = (kMaxCarrierMs / 1000 + 5) * rate;
    const int ramp = rate / 100;
    std::vector<float> w(n);
    for (int i = 0; i < n; ++i) {
        double a = std::sin(2.0 * M_PI * freq * i / rate);
        if (i < ramp)
            a *= 0.5 - 0.5 * std::cos(M_PI * i / ramp);
        w[i] = static_cast<float>(a);
    }
    return w;
}

void TxLevelWizard::startAuto()
{
    manual_ = false;
    ft8::TxLevelSearch::Params p;
    search_ = std::make_unique<ft8::TxLevelSearch>(p);
    peakPower_ = 0;
    readings_.clear();
    autoBtn_->setEnabled(false);
    manualBtn_->setEnabled(false);
    applyBtn_->setEnabled(false);
    stopBtn_->setEnabled(true);
    level_->setEnabled(false);
    progress_->setRange(0, 0);   // busy
    tell(tr("Adás… a hangszint lépésenként emelkedik."));

    carrier_ = true;
    rig_->setPtt(true);
    rig_->setMetering(true);
    audio_->play(carrier(txFreq_ + 25, audio_->playbackRate()), 0.0f);
    setGain(search_->currentGainDb());
    safety_.start();
    sinceStep_.start();
    stepTimer_.start(kFirstStepMs);
}

void TxLevelWizard::startManual()
{
    manual_ = true;
    search_.reset();
    autoBtn_->setEnabled(false);
    manualBtn_->setEnabled(false);
    stopBtn_->setEnabled(true);
    level_->setEnabled(true);
    tell(tr("Adás. Emeld a csúszkát addig, amíg a rádió ALC mérője épp megmozdul, majd vedd vissza "
                        "1–2 dB-lel, ahol már nem mozdul. Utána Alkalmaz."));
    carrier_ = true;
    rig_->setPtt(true);
    if (rig_->isOpen())
        rig_->setMetering(true);
    audio_->play(carrier(txFreq_ + 25, audio_->playbackRate()), static_cast<float>(std::pow(10.0, levelDb() / 20.0)));
    safety_.start();
}

void TxLevelWizard::stopCarrier()
{
    stepTimer_.stop();
    safety_.stop();
    if (carrier_) {
        audio_->stopPlayback();
        rig_->setPtt(false);
        rig_->setMetering(false);
        carrier_ = false;
    }
    progress_->setRange(0, 1);
    progress_->setValue(0);
    autoBtn_->setEnabled(rig_->isOpen());
    manualBtn_->setEnabled(true);
    stopBtn_->setEnabled(false);
    applyBtn_->setEnabled(true);
    level_->setEnabled(true);
}

void TxLevelWizard::onMeters(const RigMeters& m)
{
    if (!carrier_)
        return;
    if (!std::isnan(m.alc))
        alcBar_->setValue(static_cast<int>(std::lround(std::clamp(m.alc, 0.0, 1.0) * 100)));
    const double pw = !std::isnan(m.watts) ? m.watts : m.power;
    if (!std::isnan(pw)) {
        peakPower_ = std::max(peakPower_, pw);
        // Shown relative to the highest reading: the watt figure some backends
        // derive from the meter is not calibrated (an FT-891 set to 45 W read
        // "100 W"), but the ratio is what the search uses anyway.
        const int pct = peakPower_ > 0 ? static_cast<int>(std::lround(100 * pw / peakPower_)) : 0;
        powerBar_->setValue(pct);
        powerLabel_->setText(std::isnan(m.setWatts) ? QString::asprintf("%d %%", pct)
                                                    : tr("%1 % (rádión: %2 W)").arg(pct).arg(m.setWatts, 0, 'f', 0));
    }
    if (!std::isnan(m.swr))
        swrLabel_->setText(QString::asprintf("%.1f", m.swr));
    if (search_ && sinceStep_.elapsed() >= kSettleMs)
        readings_.push_back(m);
}

void TxLevelWizard::step()
{
    if (!search_ || !carrier_)
        return;
    ft8::TxMeterSample s;
    s.gainDb = search_->currentGainDb();
    // Worst case of the step for ALC and SWR, average for power.
    double alc = -1, swr = -1, pw = 0;
    int npw = 0;
    for (const auto& m : readings_) {
        if (!std::isnan(m.alc))
            alc = std::max(alc, m.alc);
        if (!std::isnan(m.swr))
            swr = std::max(swr, m.swr);
        const double p = !std::isnan(m.watts) ? m.watts : m.power;
        if (!std::isnan(p)) {
            pw += p;
            ++npw;
        }
    }
    if (alc >= 0)
        s.alc = alc;
    if (swr >= 0)
        s.swr = swr;
    if (npw)
        s.power = pw / npw;
    readings_.clear();

    if (search_->feed(s) == ft8::TxLevelSearch::State::Running) {
        setGain(search_->currentGainDb());
        sinceStep_.start();
        stepTimer_.start(kStepMs);
        return;
    }
    finishSearch();
}

void TxLevelWizard::finishSearch()
{
    using R = ft8::TxLevelSearch::Reason;
    stopCarrier();
    const double db = search_->resultDb();
    QString msg;
    switch (search_->reason()) {
    case R::AlcKnee:
        msg = tr("Kész: %1. Ennél 1 dB-lel feljebb kezdett működni az ALC, ezért ennyivel alatta maradtunk.").arg(fmtDb(db));
        break;
    case R::PowerPlateau: {
        const auto& ss = search_->samples();
        const bool hadAlc = std::any_of(ss.begin(), ss.end(), [](const ft8::TxMeterSample& x) { return x.alc.has_value(); });
        msg = hadAlc ? tr("Kész: %1. Ezen a szinten éri el a teljesítmény a csúcs kb. 90 %-át; fölötte már nem nő, "
                          "csak torzulna a jel (az ALC ennél még alig mozdult).").arg(fmtDb(db))
                     : tr("Kész: %1. A rádió nem adott ALC értéket; ezen a szinten éri el a teljesítmény a csúcs kb. "
                          "90 %-át, fölötte már nem nő.").arg(fmtDb(db));
        break;
    }
    case R::MaxDrive:
        msg = tr("A teljes digitális szinten (0 dB) sem lépett működésbe az ALC és nem telítődött a kimenet. "
                 "Emeld a hangszintet a rendszerben (pavucontrol / a rádió USB hangkártyájának hangereje) vagy a rádió "
                 "DATA bemeneti szint menüjében, majd futtasd újra.");
        break;
    case R::NoOutput:
        msg = tr("Nem mértünk kimenő teljesítményt. Ellenőrizd, hogy a PTT működik-e, és hogy a rádió a "
                 "hátsó DATA/USB bemenetről veszi-e a hangot.");
        break;
    case R::HighSwr:
        msg = tr("Leállítva: magas SWR. Ellenőrizd az antennát vagy a hangolót, mielőtt adsz!");
        break;
    case R::NoMeters:
        msg = tr("A rádió nem adott vissza ALC vagy teljesítmény értéket CAT-on. Használd a Kézi módot.");
        break;
    case R::TooHotAtMin:
        msg = tr("Az ALC még a legkisebb szinten is működik: a rendszer hangereje túl magas. Vedd le a rádió USB "
                 "hangkártyájának hangerejét (pavucontrol), majd futtasd újra.");
        break;
    case R::None:
        break;
    }
    tell(msg);
    fitLabels();
    const bool ok = search_->state() == ft8::TxLevelSearch::State::Done;
    if (ok || search_->reason() == R::TooHotAtMin)
        setGain(db);
    applyBtn_->setDefault(ok);
}
