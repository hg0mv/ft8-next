// SPDX-License-Identifier: GPL-3.0-or-later
#include "MainWindow.h"
#include "Faceplate.h"
#include "Nixie.h"
#include "TxLevelWizard.h"
#include "Theme.h"

#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QRandomGenerator>
#include <QSettings>
#include "QslUploader.h"

#include <QFile>
#include <QStandardPaths>
#include "PskReporter.h"
#include "MapWindow.h"
#include "BandWatch.h"
#include "BandWatchWindow.h"
#include "LogWindow.h"
#include "LotwUserList.h"
#include "UpdateCheck.h"
#include "core/spectrum.hpp"
#include "core/adif.hpp"
#include "core/cabrillo.hpp"
#include "core/freqplan.hpp"

#include "SettingsDialog.h"
#include "TimeSync.h"
#include "TimeSyncWindow.h"
#include "WaterfallWidget.h"
#include "WsjtxUdp.h"
#include "DesktopNotify.h"
#include "audio/AudioEngine.h"
#include "core/synth.hpp"
#include "core/wav.hpp"
#include "rig/RigControl.h"

#include <QAction>
#include <QAccessible>
#include <QApplication>
#include <QButtonGroup>
#include <QFrame>
#include <QLocale>
#include <QCheckBox>
#include <QCloseEvent>
#include <QInputDialog>
#include <QActionGroup>
#include <QComboBox>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTableView>
#include <QThreadPool>
#include <QUrl>
#include <QVBoxLayout>

#include <fftw3.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kDecodeAtSec = 14.4;      // FT8 decode point inside the 15 s period
constexpr double kFt4DecodeAtSec = 6.7;    // FT4: signals end by ~6.5 s, TX starts at 7.5 + 0.5 s
constexpr int kWfFft = 4096;

struct BandPreset {
    const char* name;
    double hz;
};
const BandPreset kBands[] = {{"160 m", 1840000},  {"80 m", 3573000},   {"60 m", 5357000},  {"40 m", 7074000},
                             {"30 m", 10136000},  {"20 m", 14074000},  {"17 m", 18100000}, {"15 m", 21074000},
                             {"12 m", 24915000},  {"10 m", 28074000},  {"6 m", 50313000},  {"2 m", 144174000}};
// Customary FT4 dial frequencies (no established FT4 channel on 160 m / 60 m).
const BandPreset kFt4Bands[] = {{"80 m", 3575000},   {"40 m", 7047500},   {"30 m", 10140000}, {"20 m", 14080000},
                                {"17 m", 18104000},  {"15 m", 21140000},  {"12 m", 24919000}, {"10 m", 28180000},
                                {"6 m", 50318000},   {"2 m", 144170000}};

qint64 utcNowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

QString stepName(ft8::QsoSequencer::Step s)
{
    using S = ft8::QsoSequencer::Step;
    switch (s) {
    case S::Idle: return QObject::tr("Szünet");
    case S::CallingCq: return QObject::tr("CQ hívás");
    case S::SendGrid: return QObject::tr("1. Hívás lokátorral");
    case S::SendReport: return QObject::tr("2. Riport küldése");
    case S::SendRReport: return QObject::tr("3. R + riport");
    case S::SendRR73: return QObject::tr("4. RR73");
    case S::Send73: return QObject::tr("5. 73");
    case S::Done: return QObject::tr("QSO kész");
    }
    return {};
}

} // namespace

MainWindow::MainWindow(bool headless, QWidget* parent) : QMainWindow(parent), headless_(headless)
{
    settings_.load();
    settings_.stateOnly = headless_;
    decoder_ = std::make_unique<ft8::Decoder>();
    ft4Decoder_ = std::make_unique<ft8::Ft4Decoder>();
    audio_ = AudioEngine::create(this);
    rig_ = new RigControl(this);
    udp_ = new WsjtxUdp(this);
    psk_ = new PskReporter(this);
    qsl_ = new QslUploader(this);
    qslLabel_ = new QLabel;
    qslLabel_->setObjectName("fieldLabel");
    connect(qsl_, &QslUploader::statusChanged, this, [this](const QString& t, bool error) {
        qslLabel_->setText(t);
        qslLabel_->setStyleSheet(error ? "color: #ff8a8a" : QString());
        if (error)
            status(t, 15000);
    });
    pskLabel_ = new QLabel;
    pskLabel_->setObjectName("fieldLabel");
    connect(psk_, &PskReporter::statusChanged, this, [this](const QString& t) { pskLabel_->setText(t); });
    timeSync_ = new TimeSync(this);
    bandWatch_ = new BandWatch(this);
    connect(bandWatch_, &BandWatch::updated, this, &MainWindow::updateBandLamps);

    wfIn_ = fftwf_alloc_real(kWfFft);
    wfOut_ = fftwf_alloc_complex(kWfFft / 2 + 1);
    wfPlan_ = reinterpret_cast<fftwf_plan_s*>(
        fftwf_plan_dft_r2c_1d(kWfFft, wfIn_, static_cast<fftwf_complex*>(wfOut_), FFTW_ESTIMATE));

    buildUi();
    loadCountryFile();
    rebuildWorked();
    statusBar()->addPermanentWidget(rigLabel_);
    statusBar()->addPermanentWidget(dtLabel_);
    statusBar()->addPermanentWidget(qslLabel_);
    statusBar()->addPermanentWidget(pskLabel_);
    applyTheme();
    applySettings(true);
    refreshRecentLog();

    connect(audio_, &AudioEngine::devicesChanged, this, [this] {
        // A USB codec came back: reconnect the streams to the remembered devices.
        static QStringList last;
        QStringList names;
        for (const auto& d : audio_->devices())
            names << d.name;
        const bool inBack = !settings_.audioIn.isEmpty() && names.contains(settings_.audioIn) && !last.contains(settings_.audioIn);
        const bool outBack = !settings_.audioOut.isEmpty() && names.contains(settings_.audioOut) && !last.contains(settings_.audioOut);
        if (!last.isEmpty() && inBack) {
            audio_->startCapture(settings_.audioIn);
            status(tr("A bemeneti hangeszköz újra elérhető, visszacsatlakoztam."), 5000);
        }
        if (!last.isEmpty() && outBack)
            audio_->startPlayback(settings_.audioOut);
        last = names;
        checkSpeechOutput();
    });
    connect(audio_, &AudioEngine::formatInfo, this, [this](const QString& m) {
        audioFormatInfo_ = audioFormatInfo_.isEmpty() || m.startsWith(audioFormatInfo_.section(':', 0, 0))
                               ? m
                               : audioFormatInfo_ + "\n" + m;
        inMeter_->setToolTip(tr("Bemeneti jelszint. Zajban kb. −40…−25 dBFS az ideális.") + "\n" + audioFormatInfo_);
        status(m, 8000);
        qInfo().noquote() << m;
    });
    connect(audio_, &AudioEngine::error, this, [this](const QString& m) { status(m, 8000); });
    connect(audio_, &AudioEngine::playbackFinished, this, [this] {
        if (transmitting_ && !tuning_)
            QTimer::singleShot(80, this, [this] { stopTransmission(true); });   // let the last buffer leave
    });
    connect(rig_, &RigControl::statusChanged, this, [this](bool open, const QString& msg) {
        rigLabel_->setToolTip(msg);
        rigLabel_->setText(rigLabel_->fontMetrics().elidedText(msg, Qt::ElideRight, rigLabel_->maximumWidth()));
        setStyleState(rigLabel_, "state", open ? "ok" : (settings_.rig.inUse() ? "bad" : ""));
        lampCat_->setState(open ? Lamp::State::Ok : (settings_.rig.inUse() ? Lamp::State::Bad : Lamp::State::Off));
        lampCat_->setStatusText(tr("CAT: %1").arg(msg));
    });
    connect(rig_, &RigControl::frequencyChanged, this, [this](double hz) { setDialFrequency(hz, false); });
    connect(udp_, &WsjtxUdp::replyRequested, this, [this](const QString& msg, int snr, quint32 df) {
        DecodeRow r;
        r.text = msg;
        r.snr = snr;
        r.freq = static_cast<int>(df);
        r.slotUtc = QDateTime::fromMSecsSinceEpoch((utcNowMs() / periodMs() - 1) * periodMs(), Qt::UTC);
        pickDecode(r);
    });
    connect(rig_, &RigControl::metersRead, this, [this](const RigMeters& r) { meters_ = r; });
    // For the status key: one reading once the transmitter is surely keyed.
    // Never before PTT: CAT traffic would delay it.
    connect(rig_, &RigControl::pttChanged, this, [this](bool on) {
        if (on && !headless_ && readerInUse())
            QTimer::singleShot(1500, this, [this] {
                if (transmitting_)
                    rig_->readMetersOnce();
            });
    });
    connect(rig_, &RigControl::problem, this, [this](const QString& msg, bool always) {
        if (always || repeats_.fresh(msg, utcNowMs()))
            say(msg, true);
    });
    connect(udp_, &WsjtxUdp::haltRequested, this, [this] { setTxEnabled(false); });
    connect(timeSync_, &TimeSync::changed, this, &MainWindow::updateClockState);
    timeSync_->check();

    lotw_ = new LotwUserList(this);
    connect(lotw_, &LotwUserList::changed, this, [this] {
        model_->updateLotw([this](const DecodeRow& r) {
            const auto pm = ft8::parseMessage(r.text.toStdString());
            return r.transmitted || !pm.valid ? QString() : lotw_->lastUpload(pm.from);
        });
    });
    lotw_->setEnabled(settings_.lotwMark);
    setUpUpdateCheck();

    timer_.setInterval(50);
    connect(&timer_, &QTimer::timeout, this, &MainWindow::tick);
    timer_.start();

    if (headless_)
        connect(statusBar(), &QStatusBar::messageChanged, this, [](const QString& t) {
            if (!t.isEmpty())
                qInfo("%s", qPrintable(t));
        });
    else if (!settings_.isComplete())
        QTimer::singleShot(300, this, [this] {
            QMessageBox::information(this, tr("Üdvözlünk!"),
                                     tr("Első indítás: add meg a hívójeled és a lokátorod, válaszd ki a rádió "
                                        "hangeszközeit és a rig típusát."));
            openSettings();
        });
    QTimer::singleShot(3000, this, [this] { checkSpeechOutput(); });
}

MainWindow::~MainWindow()
{
    timer_.stop();
    QThreadPool::globalInstance()->waitForDone();
    fftwf_destroy_plan(reinterpret_cast<fftwf_plan>(wfPlan_));
    fftwf_free(wfIn_);
    fftwf_free(wfOut_);
}

void MainWindow::buildUi()
{
    setWindowTitle("FT-8 Next");
    resize(1200, 800);

    // ---- menu
    auto* file = menuBar()->addMenu(tr("&Fájl"));
    file->addAction(tr("WAV fájl dekódolása…"), this, &MainWindow::openWav);
    file->addAction(tr("Utolsó vételi szelet mentése WAV-ba…"), this, &MainWindow::saveLastSlot);
    file->addAction(tr("Napló mappájának megnyitása"), this, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(logger_.path()).absolutePath()));
    });
    file->addAction(tr("PSK Reporter térkép: ki hall engem?"), this, [this] {
        QDesktopServices::openUrl(QUrl("https://pskreporter.info/pskmap.html?preset&callsign=" +
                                       QUrl::toPercentEncoding(settings_.myCall.toUpper()) + "&timerange=3600"));
    });
    file->addSeparator();
    file->addAction(tr("Kilépés"), this, &QWidget::close)->setShortcut(QKeySequence::Quit);
    auto* radio = menuBar()->addMenu(tr("&Rádió"));
    connect(radio, &QMenu::aboutToShow, this, [this, radio] { fillRadioMenu(radio); });
    auto* setup = menuBar()->addMenu(tr("&Beállítások"));
    setup->addAction(tr("Beállítások…"), this, &MainWindow::openSettings)->setShortcut(Qt::Key_F2);
    setup->addAction(tr("TX szint varázsló…"), this, &MainWindow::openTxLevelWizard);
    auto* view = menuBar()->addMenu(tr("&Nézet"));
    view->addAction(tr("Térkép"), this, &MainWindow::openMap)->setShortcut(Qt::Key_F3);
    view->addAction(tr("Napló"), this, &MainWindow::openLog)->setShortcut(Qt::Key_F5);
    view->addAction(tr("Időszinkron…"), this, &MainWindow::openTimeSync);
    view->addAction(tr("Sávfigyelő"), this, &MainWindow::openBandWatch)->setShortcut(Qt::Key_F7);
    auto* help = menuBar()->addMenu(tr("&Súgó"));
    help->addAction(tr("Billentyűparancsok"), this, [this] {
        QMessageBox::information(this, tr("Billentyűparancsok"),
                                 tr("F2 – Beállítások\nF6 – CQ hívás\nCtrl+T – Adás engedélyezése\n"
                                    "Esc – Adás leállítása\nF4 – DX törlése\nF3 – Térkép\nF5 – Napló\nF7 – Sávfigyelő\n"
                                    "Enter a dekódlistán – hívás\nF8 – Állapot felolvasása\nF9 – Képernyőolvasó mód"));
    });
    if (!headless_)
        help->addAction(tr("Frissítés keresése"), this, [this] { updates_->checkNow(); });
    help->addAction(tr("Névjegy"), this, [this] {
        QMessageBox::about(this, tr("FT-8 Next"),
                           tr("<b>FT-8 Next %1</b><br>Natív FT8 és FT4 program Linuxra és Windowsra.<br>Licenc: GPLv3 vagy újabb.")
                               .arg(FT8NEXT_VERSION));
    });

    // ---- top bar: a radio-style faceplate of separate blocks
    auto* top = new QWidget;
    top->setObjectName("topBar");
    auto* topL = new QHBoxLayout(top);
    topL->setContentsMargins(0, 0, 0, 0);
    topL->setSpacing(10);
    auto plate = [](const char* name = "plate") {
        auto* f = new QFrame;
        f->setObjectName(name);
        return f;
    };
    auto caption = [](const QString& t) {
        auto* l = new QLabel(t);
        l->setObjectName("caption");
        l->setFont(faceplate::captionFont(l->font()));
        return l;
    };
    const QString lcd = faceplate::lcdFamily();

    // Logo
    auto* logoBox = plate();
    auto* logoL = new QVBoxLayout(logoBox);
    logoL->setContentsMargins(16, 10, 18, 10);
    logoL->setSpacing(6);
    logo_ = new LogoMark;
    auto* name = new QLabel("FT-8 NEXT");
    QFont nameF = name->font();
    nameF.setBold(true);
    nameF.setLetterSpacing(QFont::AbsoluteSpacing, 1.8);
    name->setFont(nameF);
    logoL->addStretch();
    logoL->addWidget(logo_);
    logoL->addWidget(name);
    logoL->addStretch();

    // Mode + band
    auto* modeBox = plate();
    auto* modeG = new QGridLayout(modeBox);
    modeG->setContentsMargins(14, 8, 14, 8);
    modeG->setHorizontalSpacing(10);
    modeG->setVerticalSpacing(4);
    modeFt8_ = new QPushButton("FT8");
    modeFt4_ = new QPushButton("FT4");
    auto* modeGroup = new QButtonGroup(this);
    auto* segs = new QHBoxLayout;
    segs->setSpacing(4);
    for (auto* b : {modeFt8_, modeFt4_}) {
        b->setCheckable(true);
        b->setProperty("seg", true);
        b->setToolTip(tr("FT8: 15 s-os periódus, a legérzékenyebb.\nFT4: 7,5 s-os periódus, gyorsabb (versenyekhez), kb. 3,5 dB-lel kevésbé érzékeny."));
        modeGroup->addButton(b);
        segs->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, b] { setMode(b->text(), true); });
    }
    bandCombo_ = new QComboBox;
    bandCombo_->setAccessibleName(tr("Sáv"));
    fillBandCombo();
    connect(bandCombo_, &QComboBox::activated, this, [this](int i) { setDialFrequency(bandCombo_->itemData(i).toDouble(), true); });
    modeG->addWidget(caption(tr("Mód")), 0, 0);
    modeG->addWidget(caption(tr("Sáv")), 0, 1);
    modeG->addLayout(segs, 1, 0);
    modeG->addWidget(bandCombo_, 1, 1);

    // LCD: dial frequency, UTC clock, period progress
    auto* lcdBox = plate("lcd");
    auto* lcdL = new QHBoxLayout(lcdBox);
    lcdL->setContentsMargins(22, 8, 22, 8);
    lcdL->setSpacing(22);
    auto lcdLabel = [&](const char* obj, double scale) {
        auto* l = new QLabel;
        l->setObjectName(obj);
        QFont f(lcd);
        f.setPointSizeF(font().pointSizeF() * scale);
        l->setFont(f);
        return l;
    };
    lcdSub_ = lcdLabel("lcdSmall", 0.85);
    // Nixie tubes sized from the UI font, so they follow the system scale.
    const int em = QFontMetrics(font()).height();
    freqLabel_ = new NixieDisplay(int(em * 3.0));
    freqLabel_->setText("14.074.000");
    freqLabel_->setAccessibleName(tr("Frekvencia: %1").arg(freqLabel_->text()));
    auto* freqCol = new QVBoxLayout;
    freqCol->setSpacing(4);
    freqCol->addWidget(lcdSub_);
    freqCol->addWidget(freqLabel_);
    auto* clockCap = lcdLabel("lcdSmall", 0.85);
    clockCap->setText("UTC");
    clockLabel_ = new NixieDisplay(int(em * 2.2));
    clockLabel_->setText("00:00:00");
    auto* clockCol = new QVBoxLayout;
    clockCol->setSpacing(4);
    clockCol->addWidget(clockCap);
    clockCol->addWidget(clockLabel_);
    periodLabel_ = lcdLabel("lcdSmall", 0.85);
    periodSecs_ = lcdLabel("lcdSmall", 0.85);
    slotBar_ = new QProgressBar;
    slotBar_->setRange(0, 150);
    slotBar_->setTextVisible(false);
    slotBar_->setFixedHeight(7);
    slotBar_->setObjectName("slotBar");
    auto* perRow = new QHBoxLayout;
    perRow->addWidget(periodLabel_);
    perRow->addStretch();
    perRow->addWidget(periodSecs_);
    auto* perCol = new QVBoxLayout;
    perCol->setSpacing(6);
    perCol->addStretch();
    perCol->addLayout(perRow);
    perCol->addWidget(slotBar_);
    perCol->addStretch();
    auto* sep = new QFrame;
    sep->setObjectName("lcdLine");
    sep->setFixedWidth(1);
    lcdL->addLayout(freqCol);
    lcdL->addWidget(sep);
    lcdL->addLayout(clockCol);
    lcdL->addLayout(perCol, 1);

    // Status lamps + input level
    auto* lampBox = plate();
    auto* lampG = new QGridLayout(lampBox);
    lampG->setContentsMargins(16, 8, 16, 8);
    lampG->setHorizontalSpacing(18);
    lampG->setVerticalSpacing(5);
    lampClock_ = new StatusIcon(StatusIcon::Kind::Clock);
    lampAudio_ = new StatusIcon(StatusIcon::Kind::Speaker);
    lampTx_ = new StatusIcon(StatusIcon::Kind::Tower);
    lampCat_ = new StatusIcon(StatusIcon::Kind::Cat);
    lampClock_->setStatusText(tr("Óra: még nincs mérés"));
    lampClock_->setOnClick([this] { openTimeSync(); });
    lampAudio_->setState(Lamp::State::Bad);
    lampAudio_->setStatusText(tr("Hang: nincs kapcsolat a hangeszközzel"));
    lampTx_->setState(Lamp::State::Ok);
    lampTx_->setStatusText(tr("Adás: vétel"));
    lampCat_->setStatusText(tr("CAT: nincs rádióvezérlés"));
    auto* iconRow = new QHBoxLayout;
    iconRow->setSpacing(14);
    iconRow->addStretch();
    for (auto* icon : {lampClock_, lampAudio_, lampTx_, lampCat_})
        iconRow->addWidget(icon);
    iconRow->addStretch();
    lampG->addLayout(iconRow, 0, 0, 1, 2);
    inMeter_ = new SegmentMeter(16);
    inMeter_->setFixedHeight(8);
    inLevelLabel_ = new QLabel;
    inLevelLabel_->setObjectName("caption");
    QFont il(lcd);
    il.setPointSizeF(font().pointSizeF() * 0.85);
    inLevelLabel_->setFont(il);
    auto* inRow = new QHBoxLayout;
    inRow->setSpacing(8);
    inRow->addWidget(caption(tr("Bemenet")));
    inRow->addWidget(inMeter_, 1);
    inRow->addWidget(inLevelLabel_);
    lampG->addLayout(inRow, 1, 0, 1, 2);
    for (QWidget* w : std::initializer_list<QWidget*>{inMeter_, inLevelLabel_})
        w->setToolTip(tr("Bemeneti jelszint. Zajban kb. −40…−25 dBFS az ideális."));

    // Rig, clock and DT details live in the status bar.
    rigLabel_ = new QLabel(tr("Nincs rigvezérlés"));
    rigLabel_->setMaximumWidth(420);
    rigLabel_->setWordWrap(false);
    rigLabel_->setProperty("chip", true);
    dtLabel_ = new QLabel;
    dtLabel_->setProperty("chip", true);
    dtLabel_->setToolTip(tr("A dekódok DT-mediánja. Ha tartósan 0,5 s-nál nagyobb, ellenőrizd az órát."));

    topL->addWidget(logoBox);
    topL->addWidget(modeBox);
    topL->addWidget(lcdBox, 1);
    topL->addWidget(lampBox);
    auto field = [](const QString& t) {
        auto* l = new QLabel(t);
        l->setObjectName("fieldLabel");
        return l;
    };

    // ---- waterfall
    waterfall_ = new WaterfallWidget;
    waterfall_->setAccessibleName(tr("Vízesés: csak egérrel. TX helyet a Szabad hely gomb keres."));
    connect(waterfall_, &WaterfallWidget::rxFreqPicked, this, [this](int hz) { rxSpin_->setValue(hz); });
    connect(waterfall_, &WaterfallWidget::txFreqPicked, this, [this](int hz) { txSpin_->setValue(hz); });

    // ---- decode tables
    model_ = new DecodeTableModel(this);
    bandProxy_ = new QsoFilterModel(this);
    bandProxy_->setSourceModel(model_);
    qsoProxy_ = new QsoFilterModel(this);
    qsoProxy_->setQsoMode(true);
    qsoProxy_->setSourceModel(model_);
    auto makeView = [this](QAbstractItemModel* m, bool qso) {
        auto* v = new QTableView;
        v->setModel(m);
        v->setSelectionBehavior(QAbstractItemView::SelectRows);
        v->setSelectionMode(QAbstractItemView::SingleSelection);
        v->setEditTriggers(QAbstractItemView::NoEditTriggers);
        v->verticalHeader()->hide();
        v->setShowGrid(false);
        v->setWordWrap(false);
        v->horizontalHeader()->setStretchLastSection(false);
        v->setTabKeyNavigation(false);   // Tab leaves the list
        connect(v, &QTableView::doubleClicked, this, [this, qso](const QModelIndex& i) { rowActivated(i, qso); });
        connect(v, &QTableView::activated, this, [this, qso](const QModelIndex& i) { rowActivated(i, qso); });
        // Follow new decodes unless the user scrolled up.
        connect(m, &QAbstractItemModel::rowsInserted, v, [this, v] {
            auto* sb = v->verticalScrollBar();
            // A screen reader user reading a row is not carried away from it.
            if (sb->value() >= sb->maximum() - 3 && !(settings_.spokenList && v->hasFocus()))
                QTimer::singleShot(0, v, [v] { v->scrollToBottom(); });
        });
        return v;
    };
    bandView_ = makeView(bandProxy_, false);
    qsoView_ = makeView(qsoProxy_, true);
    bandView_->setAccessibleName(tr("Sávforgalom"));
    qsoView_->setAccessibleName(tr("Vételi frekvencia és QSO"));

    filterEdit_ = new QLineEdit;
    filterEdit_->setPlaceholderText(tr("Szűrés hívójelre, lokátorra… (pl. CQ, HA, JN97)"));
    filterEdit_->setClearButtonEnabled(true);
    connect(filterEdit_, &QLineEdit::textChanged, bandProxy_, &QsoFilterModel::setText);
    auto* clearBtn = new QPushButton(tr("Törlés"));
    connect(clearBtn, &QPushButton::clicked, model_, &DecodeTableModel::clear);

    auto* bandBox = new QGroupBox(tr("Sávforgalom"));
    auto* bandL = new QVBoxLayout(bandBox);
    auto* fl = new QHBoxLayout;
    fl->addWidget(filterEdit_);
    fl->addWidget(clearBtn);
    bandL->addLayout(fl);
    bandL->addWidget(bandView_);
    auto* qsoBox = new QGroupBox(tr("Vételi frekvencia és QSO"));
    auto* qsoL = new QVBoxLayout(qsoBox);
    qsoL->addWidget(qsoView_);

    auto* tables = new QSplitter(Qt::Horizontal);
    tables->addWidget(bandBox);
    tables->addWidget(qsoBox);
    tables->setStretchFactor(0, 3);
    tables->setStretchFactor(1, 2);

    // ---- QSO / TX panel
    auto* qsoPanel = new QGroupBox(tr("QSO"));
    auto* qp = new QGridLayout(qsoPanel);
    dxCallEdit_ = new QLineEdit;
    dxCallEdit_->setPlaceholderText(tr("DX hívójel"));
    dxCallEdit_->setMaximumWidth(140);
    connect(dxCallEdit_, &QLineEdit::editingFinished, this, [this] {
        const QString c = dxCallEdit_->text().trimmed().toUpper();
        if (!c.isEmpty() && c.toStdString() != seq_.dxCall()) {
            seq_.pick(QString("CQ %1").arg(c).toStdString(), -10);
            qsoStart_ = QDateTime::currentDateTimeUtc();
            refreshQsoPanel();
        }
    });
    dxInfo_ = new QLabel;
    stepLabel_ = new QLabel;
    nextMsgLabel_ = new QLabel;
    nextMsgLabel_->setObjectName("nextMsg");
    nextMsgLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    cqBtn_ = new QPushButton(tr("CQ hívás (F6)"));
    cqBtn_->setProperty("role", "primary");
    connect(cqBtn_, &QPushButton::clicked, this, [this] {
        seq_.callCq();
        setTxEnabled(true);
        refreshQsoPanel();
    });
    txEnableBtn_ = new QPushButton(tr("Adás engedélyezve"));
    txEnableBtn_->setCheckable(true);
    txEnableBtn_->setProperty("role", "tx");
    txEnableBtn_->setShortcut(QKeySequence("Ctrl+T"));
    connect(txEnableBtn_, &QPushButton::toggled, this, &MainWindow::setTxEnabled);
    haltBtn_ = new QPushButton(tr("Leállítás (Esc)"));
    haltBtn_->setProperty("role", "danger");
    connect(haltBtn_, &QPushButton::clicked, this, [this] {
        setTxEnabled(false);
        if (transmitting_)
            stopTransmission(false);
        seq_.halt();
        refreshQsoPanel();
    });
    tuneBtn_ = new QPushButton(tr("Hangolás"));
    tuneBtn_->setCheckable(true);
    tuneBtn_->setToolTip(tr("Folyamatos vivő a TX frekvencián: ezzel állítsd be a meghajtást úgy, hogy az ALC ne mozduljon."));
    connect(tuneBtn_, &QPushButton::toggled, this, &MainWindow::toggleTune);

    rxSpin_ = new QSpinBox;
    txSpin_ = new QSpinBox;
    for (auto* sb : {rxSpin_, txSpin_}) {
        sb->setRange(100, 4900);
        sb->setSuffix(" Hz");
        sb->setSingleStep(10);
    }
    connect(rxSpin_, &QSpinBox::valueChanged, this, [this](int v) {
        settings_.rxFreq = v;
        waterfall_->setRxFreq(v);
        qsoProxy_->setRxFreq(v);
    });
    connect(txSpin_, &QSpinBox::valueChanged, this, [this](int v) {
        settings_.txFreq = v;
        waterfall_->setTxFreq(v);
        checkTxCollision();
    });
    holdTx_ = new QCheckBox(tr("TX frekvencia rögzítése"));
    connect(holdTx_, &QCheckBox::toggled, this, [this](bool on) { settings_.holdTxFreq = on; });

    txLevel_ = new QSlider(Qt::Horizontal);
    txLevel_->setRange(-600, 0);
    txLevelLabel_ = new QLabel;
    connect(txLevel_, &QSlider::valueChanged, this, [this](int v) {
        settings_.txLevelDb = v / 10.0;
        txLevelLabel_->setText(QString::asprintf("%.1f dB", settings_.txLevelDb));
    });

    txEven_ = new QRadioButton(tr("Páros"));
    txOdd_ = new QRadioButton(tr("Páratlan"));
    txEven_->setChecked(true);
    connect(txEven_, &QRadioButton::toggled, this, [this] { checkTxCollision(); });
    auto* parity = new QButtonGroup(this);
    parity->addButton(txEven_);
    parity->addButton(txOdd_);

    freeText_ = new QLineEdit;
    freeText_->setPlaceholderText(tr("Saját üzenet (max. 13 karakter szabad szöveg vagy szabványos üzenet)"));
    connect(freeText_, &QLineEdit::returnPressed, this, [this] {
        const QString t = QString::fromStdString(ft8::normaliseMessage(freeText_->text().toStdString()));
        if (t.isEmpty()) {
            pendingFreeText_.clear();
        } else if (!ft8::packMessage(t.toStdString())) {
            status(tr("Ez az üzenet nem küldhető FT8-ban (túl hosszú vagy érvénytelen karakter)."), 6000);
            return;
        } else {
            pendingFreeText_ = t;
            setTxEnabled(true);
        }
        refreshQsoPanel();
    });

    stepLeds_ = new StepLeds({tr("CQ"), tr("Hív"), tr("Rip"), tr("R+rip"), tr("RR73"), tr("73")});
    QFont dxf(faceplate::lcdFamily());
    dxf.setPointSizeF(font().pointSizeF() * 2.0);
    dxCallEdit_->setFont(dxf);
    dxCallEdit_->setMaximumWidth(220);
    auto* nextBox = new QFrame;
    nextBox->setObjectName("lcd");
    auto* nb = new QVBoxLayout(nextBox);
    nb->setContentsMargins(12, 6, 12, 8);
    nb->setSpacing(2);
    auto* nextCap = new QLabel(tr("Következő"));
    nextCap->setObjectName("lcdSmall");
    nextCap->setFont(faceplate::captionFont(nextCap->font()));
    QFont nmf(faceplate::lcdFamily());
    nmf.setPointSizeF(font().pointSizeF() * 1.45);
    nextMsgLabel_->setFont(nmf);
    nb->addWidget(nextCap);
    auto* nextRow = new QHBoxLayout;
    nextRow->addWidget(nextMsgLabel_, 1);
    stepLabel_->setObjectName("lcdSmall");
    nextRow->addWidget(stepLabel_);
    nb->addLayout(nextRow);

    int row = 0;
    qp->setHorizontalSpacing(10);
    qp->setVerticalSpacing(8);
    qp->addWidget(dxCallEdit_, row, 0, 1, 2);
    qp->addWidget(dxInfo_, row, 2, 1, 3);
    qp->addWidget(stepLeds_, ++row, 0, 1, 5);
    qp->addWidget(nextBox, ++row, 0, 1, 5);
    qp->addWidget(freeText_, ++row, 0, 1, 5);
    auto* btns = new QHBoxLayout;
    btns->addWidget(cqBtn_);
    btns->addWidget(tuneBtn_);
    btns->addWidget(haltBtn_);
    btns->addStretch();
    btns->addWidget(txEnableBtn_);
    qp->addLayout(btns, ++row, 0, 1, 5);

    auto* txPanel = new QGroupBox(tr("Frekvencia és adás"));
    auto* tp = new QGridLayout(txPanel);
    tp->setHorizontalSpacing(10);
    tp->setVerticalSpacing(8);
    tp->addWidget(field(tr("RX")), 0, 0);
    tp->addWidget(rxSpin_, 0, 1);
    tp->addWidget(field(tr("TX")), 1, 0);
    tp->addWidget(txSpin_, 1, 1);
    tp->addWidget(holdTx_, 2, 0, 1, 2);
    clearTxBtn_ = new QPushButton(tr("Szabad hely"));
    clearTxBtn_->setToolTip(tr("A TX frekvenciát a legközelebbi olyan helyre teszi, ahol az utolsó két percben "
                               "senki nem adott a te periódusodban."));
    connect(clearTxBtn_, &QPushButton::clicked, this, &MainWindow::pickClearTxFrequency);
    tp->addWidget(clearTxBtn_, 2, 2);
    tp->addWidget(txEven_, 0, 2);
    tp->addWidget(txOdd_, 1, 2);
    tp->addWidget(field(tr("Adási szint")), 3, 0);
    tp->addWidget(txLevel_, 3, 1, 1, 1);
    auto* lvl = new QHBoxLayout;
    lvl->setSpacing(10);
    txLevelLabel_->setMinimumWidth(QFontMetrics(txLevelLabel_->font()).horizontalAdvance("-60.0 dB") + 4);
    lvl->addWidget(txLevelLabel_);
    auto* wizBtn = new QPushButton(tr("Varázsló…"));
    wizBtn->setToolTip(tr("A rádió ALC és teljesítmény mérője alapján automatikusan beállítja az adási szintet."));
    connect(wizBtn, &QPushButton::clicked, this, &MainWindow::openTxLevelWizard);
    lvl->addWidget(wizBtn);
    tp->addLayout(lvl, 3, 2);
    houndCheck_ = new QCheckBox(tr("Hound mód (DXpedíció hívása)"));
    houndCheck_->setToolTip(tr("Fox/Hound: egy DXpedíciót (Fox) hívsz. Kattints duplán a Fox üzenetére. "
                               "SuperFox adást nem vesz."));
    connect(houndCheck_, &QCheckBox::toggled, this, &MainWindow::setHound);
    tp->addWidget(houndCheck_, 4, 0, 1, 3);

    auto* bottom = new QWidget;
    auto* bl = new QHBoxLayout(bottom);
    bl->setContentsMargins(0, 0, 0, 0);
    bl->setSpacing(8);
    bl->addWidget(qsoPanel, 3);
    bl->addWidget(txPanel, 2);

    auto* vsplit = new QSplitter(Qt::Vertical);
    // Waterfall brightness: a vertical slider beside the waterfall.
    auto* wfBox = new QWidget;
    auto* wfL = new QHBoxLayout(wfBox);
    wfL->setContentsMargins(0, 0, 0, 0);
    wfL->setSpacing(4);
    auto* wfBright = new QSlider(Qt::Vertical);
    wfBright->setRange(-20, 20);
    wfBright->setAccessibleName(tr("Vízesés fényereje"));
    wfBright->setToolTip(tr("Vízesés fényereje"));
    connect(wfBright, &QSlider::valueChanged, this, [this](int v) {
        waterfall_->setBrightness(v);
        QSettings().setValue("waterfall/brightness", v);
    });
    wfBright->setValue(QSettings().value("waterfall/brightness", 0).toInt());
    waterfall_->setBrightness(wfBright->value());
    wfL->addWidget(waterfall_, 1);
    wfL->addWidget(wfBright);
    vsplit->addWidget(wfBox);
    vsplit->addWidget(tables);
    vsplit->setStretchFactor(0, 1);
    vsplit->setStretchFactor(1, 3);

    auto* central = new QWidget;
    auto* cl = new QVBoxLayout(central);
    cl->setContentsMargins(8, 4, 8, 6);
    cl->setSpacing(6);
    cl->addWidget(top);
    cl->addWidget(vsplit, 1);
    cl->addWidget(bottom);
    setCentralWidget(central);
    statusRead_ = new QLineEdit;
    statusRead_->setReadOnly(true);
    statusRead_->setAccessibleName(tr("Állapot"));
    statusRead_->setMinimumWidth(420);
    statusRead_->hide();
    statusBar()->addPermanentWidget(statusRead_);
    statusHide_.setSingleShot(true);
    connect(&statusHide_, &QTimer::timeout, this, [this] {
        if (!statusRead_->hasFocus())
            statusRead_->hide();
    });
    rxSpin_->setAccessibleName(tr("RX frekvencia"));
    txSpin_->setAccessibleName(tr("TX frekvencia"));
    txLevel_->setAccessibleName(tr("Adási szint"));
    dxCallEdit_->setAccessibleName(tr("DX hívójel"));
    freeText_->setAccessibleName(tr("Saját üzenet"));
    filterEdit_->setAccessibleName(tr("Szűrő"));
    // Tab goes the way a QSO does: lists, message, buttons, frequencies, the rest.
    const std::initializer_list<QWidget*> order {
        bandView_, qsoView_, dxCallEdit_, freeText_, cqBtn_, tuneBtn_, haltBtn_, txEnableBtn_,
        rxSpin_, txSpin_, holdTx_, clearTxBtn_, txEven_, txOdd_, txLevel_, wizBtn, houndCheck_,
        bandCombo_, modeFt8_, modeFt4_, lampClock_, lampAudio_, lampTx_, lampCat_, filterEdit_, clearBtn, wfBright};
    for (auto it = order.begin(); it + 1 != order.end(); ++it)
        setTabOrder(*it, *(it + 1));
    bandView_->setFocus();
    // Panel titles read like the labels on a front panel.
    for (auto* g : central->findChildren<QGroupBox*>())
        g->setTitle(g->title().toUpper());
    statusBar()->showMessage(tr("Napló: %1").arg(logger_.path()));
}

void MainWindow::applyTheme()
{
    qApp->setStyle("Fusion");
    const Theme theme = Theme::make();
    qApp->setPalette(theme.palette());
    qApp->setStyleSheet(theme.styleSheet());
    logo_->setColour(theme.accent);
    const QColor off(0x2a, 0x2d, 0x29);
    inMeter_->setColours(theme.ok, theme.accent, off);
    stepLeds_->setColours(theme.ok, theme.accent, off, theme.text, theme.muted);
    bandProxy_->setSpoken(settings_.spokenList);
    qsoProxy_->setSpoken(settings_.spokenList);
    setupColumns(bandView_);
    setupColumns(qsoView_);
}

void MainWindow::setupColumns(QTableView* v)
{
    QFont f(faceplate::lcdFamily());
    f.setStyleHint(QFont::Monospace);
    f.setPointSize(settings_.decodeFontPt);
    v->setFont(f);
    v->verticalHeader()->setDefaultSectionSize(QFontMetrics(f).height() + 8);
    auto* header = v->horizontalHeader();
    header->setVisible(!settings_.spokenList);
    if (settings_.spokenList) {
        header->setSectionResizeMode(0, QHeaderView::Stretch);
        return;
    }
    // Fixed number columns, sized from the font: ResizeToContents does not follow
    // rows that a filter proxy lets through later, which left the QSO pane's
    // columns squeezed to "1…".
    header->setSectionResizeMode(QHeaderView::Fixed);
    header->setSectionResizeMode(DecodeTableModel::Message, QHeaderView::Stretch);
    header->setSectionResizeMode(DecodeTableModel::Country, QHeaderView::Stretch);
    const QFontMetrics fm(f);
    const int pad = 2 * fm.horizontalAdvance(' ') + 4;
    const QFontMetrics hm(header->font());
    auto width = [&](const QString& sample, int col) {
        const QString head = v->model()->headerData(col, Qt::Horizontal).toString();
        header->resizeSection(col, std::max(fm.horizontalAdvance(sample), hm.horizontalAdvance(head)) + pad);
    };
    width("000000", DecodeTableModel::Time);
    width("-24", DecodeTableModel::Snr);
    width("-0.0", DecodeTableModel::Dt);
    width("0000", DecodeTableModel::Freq);
    // the QSO panel shows the DX's country
    v->setColumnHidden(DecodeTableModel::Country, v == qsoView_);
}

void MainWindow::applySettings(bool reopenDevices)
{
    timeSync_->setNtpServer(settings_.ntpServer, settings_.ntpCheck);
    seq_.setStation(settings_.myCall.toStdString(), settings_.myGrid.toStdString());
    seq_.setMaxRetries(settings_.maxRetries);
    applyContest();
    auto opt = decoder_->options();
    opt.minFreq = static_cast<float>(settings_.decoderMinFreq);
    opt.maxFreq = static_cast<float>(settings_.decoderMaxFreq);
    decoder_->setOptions(opt);
    ft4Decoder_->setOptions(opt);
    setMode(settings_.mode, false);
    waterfall_->setRange(std::max(0.0, settings_.decoderMinFreq - 100), settings_.decoderMaxFreq + 100);
    rxSpin_->setValue(settings_.rxFreq);
    txSpin_->setValue(settings_.txFreq);
    holdTx_->setChecked(settings_.holdTxFreq);
    txLevel_->setValue(static_cast<int>(std::lround(settings_.txLevelDb * 10)));
    txLevelLabel_->setText(QString::asprintf("%.1f dB", settings_.txLevelDb));
    udp_->setTarget(settings_.udpHost, static_cast<quint16>(settings_.udpPort), settings_.udpEnabled);
    updateMap();
    psk_->configure(settings_.pskEnabled, settings_.myCall, settings_.myGrid, settings_.pskAntenna);
    bandWatch_->configure(settings_.myCall, settings_.myGrid);
    if (bandWatch_->isEnabled() != QSettings().value("bandwatch/enabled", false).toBool())
        bandWatch_->setEnabled(!bandWatch_->isEnabled());
    qsl_->configure(settings_.qsl);
    setDialFrequency(settings_.dialFreq, false);
    if (reopenDevices) {
        if (audio_->isConnected()) {
            audio_->startCapture(settings_.audioIn);
            audio_->startPlayback(settings_.audioOut);
        } else {
            status(audio_->lastError(), 15000);
        }
        rig_->open(settings_.rig);
    }
    QString title = settings_.myCall.isEmpty() ? QString("FT-8 Next") : QString("FT-8 Next – %1").arg(settings_.myCall);
    if (settings_.contest > 0)   // easy to forget after the weekend
        title += QString(" · %1").arg(QStringList{"", "NA VHF", "WW Digi", "ARRL Digi", "Field Day", "FT Roundup",
                                                      "EU VHF"}
                                          .value(settings_.contest));
    setWindowTitle(title);
    if (!ft8::validExchange(seq_.contest(), ownExchange()))
        warnExchange();
    refreshQsoPanel();
}

double MainWindow::decodeAtSec() const
{
    return isFt4() ? kFt4DecodeAtSec : kDecodeAtSec;
}

std::vector<ft8::Decode> MainWindow::runDecoder(const float* samples, int count)
{
    return isFt4() ? ft4Decoder_->decode(samples, count, &hashes_) : decoder_->decode(samples, count, &hashes_);
}

void MainWindow::fillBandCombo()
{
    QSignalBlocker b(bandCombo_);
    bandCombo_->clear();
    if (isFt4())
        for (const auto& p : kFt4Bands)
            bandCombo_->addItem(p.name, p.hz);
    else
        for (const auto& p : kBands)
            bandCombo_->addItem(p.name, p.hz);
    updateBandLamps();
}

// A small lamp before each band in the band selector, from the band monitor.
void MainWindow::updateBandLamps()
{
    if (!bandWatch_ || !bandCombo_)
        return;
    const Theme t = Theme::make();
    const int sz = QFontMetrics(bandCombo_->font()).height();
    for (int i = 0; i < bandCombo_->count(); ++i) {
        const ft8::Opening o = bandWatch_->isEnabled() ? bandWatch_->openingOf(bandCombo_->itemText(i))
                                                       : ft8::Opening::None;
        if (!bandWatch_->isEnabled()) {
            bandCombo_->setItemIcon(i, QIcon());
            continue;
        }
        QPixmap pm(sz * 2, sz * 2);
        pm.setDevicePixelRatio(2);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(o == ft8::Opening::Good   ? t.ok
                   : o == ft8::Opening::Open ? t.lcdText
                   : o == ft8::Opening::Weak ? t.lcdDim
                                             : QColor(0x3a, 0x34, 0x2c));
        p.drawEllipse(QRectF(sz * 0.3, sz * 0.3, sz * 0.4, sz * 0.4));
        p.end();
        bandCombo_->setItemIcon(i, QIcon(pm));
    }
}

void MainWindow::openBandWatch()
{
    if (!bandWin_) {
        // Opening the monitor for the first time switches the queries on.
        QSettings s;
        if (!s.contains("bandwatch/enabled")) {
            s.setValue("bandwatch/enabled", true);
            bandWatch_->setEnabled(true);
        }
        bandWin_ = new BandWatchWindow(bandWatch_, this);
        connect(bandWin_->chart(), &BandChart::bandActivated, this, [this](const QString& band) {
            const int i = bandCombo_->findText(band);
            if (i < 0) {
                status(tr("%1: ebben a módban nincs sávkiosztás").arg(band), 8000);
                return;
            }
            bandCombo_->setCurrentIndex(i);
            setDialFrequency(bandCombo_->itemData(i).toDouble(), true);
        });
    }
    bandWin_->setCurrentBand(bandCombo_->currentIndex() >= 0 ? bandCombo_->currentText() : QString());
    bandWin_->show();
    bandWin_->raise();
    bandWin_->activateWindow();
}

// Switch between FT8 and FT4. With retune, a dial sitting on one mode's
// channel moves to the other mode's channel on the same band.
void MainWindow::setMode(const QString& mode, bool retune)
{
    const QString m = mode == "FT4" ? "FT4" : "FT8";
    modeFt8_->setChecked(m == "FT8");
    modeFt4_->setChecked(m == "FT4");
    if (m == currentMode_)
        return;
    const QString band = bandCombo_->currentIndex() >= 0 ? bandCombo_->currentText() : QString();
    settings_.mode = m;
    currentMode_ = m;
    houndCheck_->setChecked(false);
    updateHoundAvailable();
    fillBandCombo();
    slotBar_->setRange(0, static_cast<int>(periodMs() / 100));
    waterfall_->setSignalWidth(isFt4() ? ft8::kFt4SignalWidthHz : ft8::kSignalWidthHz);
    txEven_->setText(isFt4() ? tr("Páros (00/15/30/45)") : tr("Páros (00/30)"));
    txOdd_->setText(isFt4() ? tr("Páratlan (07,5/22,5/…)") : tr("Páratlan (15/45)"));
    udp_->setMode(m);
    psk_->setMode(m);
    // Period indices and history of the other mode mean nothing now.
    if (transmitting_)
        stopTransmission(false);
    setTxEnabled(false);
    lastSlot_ = decodedSlot_ = txSlot_ = -1;
    heard_.clear();
    if (retune) {
        const int i = bandCombo_->findText(band);
        if (i >= 0)
            setDialFrequency(bandCombo_->itemData(i).toDouble(), true);
        else
            setDialFrequency(settings_.dialFreq, false);
        settings_.save();
        status(m == "FT4" ? tr("FT4 mód: 7,5 s-os periódusok") : tr("FT8 mód: 15 s-os periódusok"), 6000);
    } else {
        setDialFrequency(settings_.dialFreq, false);
    }
    sendUdpStatus();
}

void MainWindow::loadCountryFile()
{
    // A newer cty.dat in the data folder overrides the bundled copy.
    const QString user = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/cty.dat";
    for (const QString& path : {user, QStringLiteral(":/cty/cty.dat")}) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QByteArray data = f.readAll();
        if (cty_.load(std::string_view(data.constData(), data.size()))) {
            qInfo().noquote() << "Country file" << path << "version" << QString::fromStdString(cty_.version());
            return;
        }
    }
    qWarning() << "No usable cty.dat";
}

void MainWindow::rebuildWorked()
{
    worked_.clear();
    QStringList files{logger_.path()};
    files += settings_.extraLogs;
    int total = 0;
    for (const QString& path : files) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QByteArray data = f.readAll();
        total += worked_.addAdif(std::string_view(data.constData(), data.size()), cty_);
    }
    qInfo().noquote() << QString("Worked-before index: %1 QSOs from %2 log(s)").arg(total).arg(files.size());
}

ft8::AlertOptions MainWindow::alertOptions() const
{
    ft8::AlertOptions o;
    o.newDxcc = settings_.alertNewDxcc;
    o.newDxccBand = settings_.alertNewDxccBand;
    o.newGrid = settings_.alertNewGrid;
    o.newGridBand = settings_.alertNewGridBand;
    o.newCall = settings_.alertNewCall;
    o.newCallBand = settings_.alertNewCallBand;
    return o;
}

int MainWindow::alertFor(const std::string& call, const std::string& grid) const
{
    const std::string band = AdifLogger::bandFor(settings_.dialFreq).toStdString();
    if (dupes_.count(ft8::dupeKey(call, band)))
        return DecodeTableModel::kDupe;
    return static_cast<int>(worked_.classify(call, grid, band, cty_, alertOptions()));
}

QString MainWindow::countryOf(const std::string& call) const
{
    const auto ci = cty_.lookup(call);
    if (!ci)
        return {};
    // A few cty.dat names are long for a table column.
    QString n = QString::fromStdString(cty_.entities()[ci->entity].name);
    if (n == "Fed. Rep. of Germany")
        n = "Germany";
    else if (n == "Sov Mil Order of Malta")
        n = "SMOM";
    return n;
}

// Desktop notification for a new DXCC, at most once per
// station per 15 minutes.
void MainWindow::notifyAlert(const QString& call, const QString& country, int alert)
{
    if (!settings_.alertNotify || alert < static_cast<int>(ft8::Alert::NewDxccBand))
        return;
    const qint64 now = utcNowMs();
    if (now - notified_.value(call, -1e12) < 15 * 60 * 1000)
        return;
    notified_[call] = now;
    desktopNotify(tr("CQ: %1").arg(call), tr("%1 – %2, %3").arg(call, country, DecodeTableModel::alertName(alert)));
}

void MainWindow::setDialFrequency(double hz, bool commandRig)
{
    settings_.dialFreq = hz;
    {
        // LCD style, grouped like a radio display: 14.074.000
        const qint64 h = std::llround(hz);
        // Below 10 MHz the first tube stays dark, so the row keeps its width across bands.
        freqLabel_->setText(QString::asprintf("%2lld.%03lld.%03lld", h / 1000000, (h / 1000) % 1000, h % 1000));
        freqLabel_->setAccessibleName(tr("Frekvencia: %1").arg(freqLabel_->text()));
    }
    int best = -1;
    for (int i = 0; i < bandCombo_->count(); ++i)
        if (std::fabs(bandCombo_->itemData(i).toDouble() - hz) < 30000)
            best = i;
    bandCombo_->setCurrentIndex(best);
    if (bandWin_)
        bandWin_->setCurrentBand(best >= 0 ? bandCombo_->itemText(best) : QString());
    if (best >= 0) {
        const QString band = bandCombo_->itemText(best);
        // A new band: offer to clear the map of the old band's stations.
        if (!lastBand_.isEmpty() && band != lastBand_ &&
            std::any_of(stations_.cbegin(), stations_.cend(), [](const HeardStation& h) { return !h.grid.isEmpty(); })) {
            if (!mapWin_)
                openMapWindow(false);
            mapWin_->offerClear(band);
        }
        lastBand_ = band;
    }
    lcdSub_->setText((best >= 0 ? bandCombo_->itemText(best) + " · " : QString()) + currentMode_ + " · MHz");
    if (commandRig)
        rig_->setFrequency(hz);
}

void MainWindow::tick()
{
    const qint64 now = utcNowMs();
    const qint64 slot = now / periodMs();
    const qint64 slotStart = slot * periodMs();
    const double sec = (now - slotStart) / 1000.0;

    clockLabel_->setText(QDateTime::fromMSecsSinceEpoch(now, Qt::UTC).toString("HH:mm:ss"));
    slotBar_->setValue(static_cast<int>(sec * 10));
    periodLabel_->setText(tr("Periódus · %1").arg(slot % 2 == 0 ? tr("Páros") : tr("Páratlan")).toUpper());
    periodSecs_->setText(QLocale().toString(sec, 'f', 1) + " s");
    const float inDb = std::max(-80.0f, audio_->inputLevelDb());
    inMeter_->setValue((inDb + 80.0) / 80.0);
    inMeter_->setAccessibleName(tr("Bemenet: %1 dBFS").arg(static_cast<int>(inDb)));
    inLevelLabel_->setText(QString::number(static_cast<int>(inDb)));
    const auto audioState = !audio_->isConnected() ? Lamp::State::Bad
                            : inDb > -8            ? Lamp::State::Warn
                                                   : Lamp::State::Ok;
    if (audioState != lampAudio_->state()) {
        lampAudio_->setState(audioState);
        lampAudio_->setStatusText(audioState == Lamp::State::Bad    ? tr("Hang: nincs kapcsolat a hangeszközzel")
                               : audioState == Lamp::State::Warn ? tr("Hang: túl erős a bemenet")
                                                                 : tr("Hang: rendben"));
    }
    const auto txState = transmitting_ ? Lamp::State::Tx : Lamp::State::Ok;
    if (txState != lampTx_->state()) {
        lampTx_->setState(txState);
        lampTx_->setStatusText(transmitting_ ? tr("Adás: adásban") : tr("Adás: vétel"));
    }

    // The end of playback releases the rig; if the sound system never reports it,
    // the time does.
    if (transmitting_ && txDeadlineMs_ && now > txDeadlineMs_) {
        stopTransmission(false);
        status(tr("Az adás nem fejeződött be időben, leállítottam: ellenőrizd a hangeszközt."), 15000);
    }

    if (slot != lastSlot_) {
        lastSlot_ = slot;
        waterfall_->addSlotMarker();
        if (++heartbeatCounter_ % 1 == 0)
            udp_->sendHeartbeat();
        if (heartbeatCounter_ % 40 == 0)
            timeSync_->check();
    }
    if (now - lastWaterfallMs_ >= 160) {
        lastWaterfallMs_ = now;
        // During TX, and briefly after it while the receiver's AGC recovers,
        // the input carries our own signal: keep it out of the waterfall.
        if (transmitting_ || now - txEndMs_ < 800)
            waterfall_->addTxLine();
        else
            updateWaterfall();
    }
    if (sec >= decodeAtSec() && decodedSlot_ != slot && audio_->isConnected()) {
        decodedSlot_ = slot;
        if (txSlot_ != slot)   // we cannot hear while transmitting
            startDecode(slotStart);
    }
    maybeStartTx(slotStart, sec);
}

void MainWindow::updateWaterfall()
{
    std::vector<float> s;
    audio_->latestSamples(kWfFft, s);
    for (int i = 0; i < kWfFft; ++i) {
        const float w = 0.5f - 0.5f * std::cos(2.0f * float(M_PI) * i / (kWfFft - 1));
        wfIn_[i] = s[i] * w;
    }
    fftwf_execute(reinterpret_cast<fftwf_plan>(wfPlan_));
    auto* out = static_cast<fftwf_complex*>(wfOut_);
    std::vector<float> db(kWfFft / 2);
    for (int b = 0; b < kWfFft / 2; ++b)
        db[b] = 10.0f * std::log10(out[b][0] * out[b][0] + out[b][1] * out[b][1] + 1e-12f);
    waterfall_->addLine(db, double(ft8::kSampleRate) / kWfFft);
    if (headless_ && (webLine_ = !webLine_)) {   // about three a second is enough on a phone
        const std::string line = ft8::webSpectrum(db, double(ft8::kSampleRate) / kWfFft, webFloor_);
        emit spectrumLine(QByteArray::fromStdString(line));
    }
}

void MainWindow::startDecode(qint64 slotStartMs)
{
    if (decoding_.exchange(true))
        return;   // previous decode still running (very slow machine)
    // AP context for this slot (safe to change: no decode is running now).
    {
        auto opt = decoder_->options();
        opt.apEnabled = settings_.apDecoding;
        opt.apCq = true;
        opt.apMyCall = settings_.myCall.toUpper().toStdString();
        const auto st = seq_.step();
        const bool inQso = st != ft8::QsoSequencer::Step::Idle && st != ft8::QsoSequencer::Step::Done &&
                           st != ft8::QsoSequencer::Step::CallingCq;
        opt.apDxCall = !inQso ? std::string() : seq_.hound() ? ft8::baseCall(seq_.dxCall()) : seq_.dxCall();
        decoder_->setOptions(opt);
        ft4Decoder_->setOptions(opt);
    }
    auto samples = std::make_shared<std::vector<float>>();
    const int missing = audio_->readCaptured(slotStartMs, static_cast<int>(decodeAtSec() * ft8::kSampleRate), *samples);
    lastSlotAudio_ = samples;
    lastSlotStartMs_ = slotStartMs;
    QPointer<MainWindow> self(this);
    const bool ft4 = isFt4();
    QThreadPool::globalInstance()->start([this, self, samples, slotStartMs, missing, ft4] {
        QElapsedTimer t;
        t.start();
        auto res = ft4 ? ft4Decoder_->decode(samples->data(), static_cast<int>(samples->size()), &hashes_)
                       : decoder_->decode(samples->data(), static_cast<int>(samples->size()), &hashes_);
        const qint64 ms = t.elapsed();
        decoding_ = false;
        if (!self)
            return;
        QMetaObject::invokeMethod(self, [this, res = std::move(res), slotStartMs, ms, missing] {
            handleDecodes(slotStartMs, res, true);
            const QString msg = tr("%1 UTC: %2 dekód, %3 ms%4")
                                    .arg(QDateTime::fromMSecsSinceEpoch(slotStartMs, Qt::UTC).toString("HH:mm:ss"))
                                    .arg(res.size())
                                    .arg(ms)
                                    .arg(missing > ft8::kSampleRate / 2
                                             ? tr(" (hiányzó hang: %1 s)").arg(missing / double(ft8::kSampleRate), 0, 'f', 1)
                                             : QString());
            qInfo().noquote() << msg;
            if (!transmitting_)
                statusBar()->showMessage(msg, 12000);
        }, Qt::QueuedConnection);
    });
}

void MainWindow::handleDecodes(qint64 slotStartMs, const std::vector<ft8::Decode>& decodes, bool live)
{
    const QDateTime slotUtc = QDateTime::fromMSecsSinceEpoch(slotStartMs, Qt::UTC);
    QVector<DecodeRow> rows;
    const std::string me = settings_.myCall.toUpper().toStdString();
    bool first = true;
    std::vector<float> slotDts;
    for (const auto& d : decodes) {
        DecodeRow r;
        r.slotUtc = slotUtc;
        r.snr = static_cast<int>(d.snr);
        r.dt = d.dt;
        r.freq = static_cast<int>(std::lround(d.freq));
        r.text = QString::fromStdString(d.text);
        r.apType = d.apType;
        const auto pm = ft8::parseMessage(d.text);
        r.isCq = pm.cq;
        r.toMe = !me.empty() && (pm.to == me || pm.rr73To == me);
        r.fromDx = !seq_.dxCall().empty() && pm.from == seq_.dxCall();
        if (pm.valid && !pm.from.empty() && pm.from.front() != '<' && pm.from != me) {
            const std::string grid = ft8::isGrid4(pm.extra) ? pm.extra : std::string();
            r.country = countryOf(pm.from);
            r.alert = alertFor(pm.from, grid);
            r.lotwDate = lotw_->lastUpload(pm.from);
            if (live && pm.cq && !d.apType)
                notifyAlert(QString::fromStdString(pm.from), r.country, r.alert);
        }
        if (pm.valid && !pm.from.empty() && pm.from.front() != '<') {
            auto& hs = stations_[QString::fromStdString(pm.from)];
            if (ft8::isGrid4(pm.extra))
                hs.grid = QString::fromStdString(pm.extra);
            hs.row = r;
        }
        r.slotStart = first;
        first = false;
        rows.push_back(r);
        if (live)
            udp_->sendDecode(slotUtc.time(), r.snr, r.dt, static_cast<quint32>(r.freq), r.text);
        if (live)
            slotDts.push_back(d.dt);
        if (live)
            heard_.push_back({slotStartMs, r.freq, r.text});
        // PSK Reporter: the sending station, with its locator when the message carries one.
        if (live && !d.apType && pm.valid && !pm.from.empty() && settings_.dialFreq > 0)
            psk_->addSpot(QString::fromStdString(pm.from),
                          ft8::isGrid4(pm.extra) ? QString::fromStdString(pm.extra) : QString(),
                          static_cast<quint64>(std::llround(settings_.dialFreq + d.freq)), r.snr, slotStartMs);
    }
    // Keep two minutes.
    heard_.erase(std::remove_if(heard_.begin(), heard_.end(),
                                [&](const Heard& h) { return h.slotMs < slotStartMs - 120000; }),
                 heard_.end());
    if (live)
        checkTxCollision();
    model_->append(rows);
    // One short announcement for the whole period (a WAV file too: it was asked for).
    const auto spoken = speech::slotAnnouncement(alertsSaid_.filter(rows, utcNowMs()), settings_.speakCq);
    say(spoken.text, spoken.urgent);
    updateMap();

    // Clock health from the DT of live decodes (a WAV file says nothing about our clock).
    if (live)
        timeSync_->addSlot(slotStartMs, slotDts);

    if (!live)
        return;
    // Feed the sequencer: our DX first (strongest evidence), then the rest.
    const int parity = slotParity(slotStartMs);
    for (const auto& d : decodes) {
        const auto before = seq_.step();
        const auto res = seq_.onReceived(d.text, static_cast<int>(d.snr));
        if (res.changed) {
            if (before == ft8::QsoSequencer::Step::CallingCq) {
                qsoStart_ = QDateTime::currentDateTimeUtc();
                txEven_->setChecked(parity == 1);
                txOdd_->setChecked(parity == 0);
            }
            if (!settings_.holdTxFreq && before == ft8::QsoSequencer::Step::CallingCq)
                rxSpin_->setValue(static_cast<int>(std::lround(d.freq)));
        }
        if (seq_.hound() && seq_.step() == ft8::QsoSequencer::Step::SendRReport && d.freq < 1000) {
            const auto pm = ft8::parseMessage(d.text);
            if (pm.to == me && !pm.extra.empty() && (pm.extra[0] == '+' || pm.extra[0] == '-'))
                houndFoxFreq_ = static_cast<int>(std::lround(d.freq));
        }
        if (res.logQso) {
            logQso();
            if (seq_.hound() && houndCallFreq_ > 0)
                txSpin_->setValue(houndCallFreq_);   // back to the calling frequency
        }
    }
    refreshQsoPanel();
    sendUdpStatus();
}

void MainWindow::rowActivated(const QModelIndex& index, bool qsoView)
{
    const QModelIndex src = qsoView ? qsoProxy_->mapToSource(index) : bandProxy_->mapToSource(index);
    if (src.isValid())
        pickDecode(model_->row(src.row()));
}

void MainWindow::pickDecode(const DecodeRow& row)
{
    if (row.transmitted || settings_.myCall.isEmpty())
        return;
    if (seq_.hound() && row.freq >= 1000) {
        status(tr("Ez nem a Fox: ő 1000 Hz alatt ad."), 6000);
        return;
    }
    const auto res = seq_.pick(row.text.toStdString(), row.snr);
    if (!res.changed)
        return;
    qsoStart_ = QDateTime::currentDateTimeUtc();
    // Answer in the opposite period from the one we heard them in.
    const int parity = slotParity(row.slotUtc.toMSecsSinceEpoch());
    txEven_->setChecked(parity == 1);
    txOdd_->setChecked(parity == 0);
    rxSpin_->setValue(row.freq);
    if (seq_.hound())
        houndFoxFreq_ = row.freq;
    else if (!settings_.holdTxFreq)
        txSpin_->setValue(row.freq);
    pendingFreeText_.clear();
    if (res.logQso)
        logQso();
    setTxEnabled(true);
    refreshQsoPanel();
}

// A change of contest changes the exchange: any QSO in progress is dropped.
std::string MainWindow::ownExchange() const
{
    switch (static_cast<ft8::Contest>(settings_.contest)) {
    case ft8::Contest::FieldDay: return (settings_.fdClass + " " + settings_.fdSection).toStdString();
    case ft8::Contest::Roundup: return settings_.ruState.toStdString();
    case ft8::Contest::EuVhf: return settings_.myGrid.toStdString();
    default: return {};
    }
}

void MainWindow::refreshDupes()
{
    dupes_.clear();
    const QDate today = QDateTime::currentDateTimeUtc().date();
    const std::string id = ft8::contestId(seq_.contest(), today.month());
    QFile f(logger_.path());
    if (id.empty() || !f.open(QIODevice::ReadOnly))
        return;
    const QByteArray data = f.readAll();
    dupes_ = ft8::contestWorked(ft8::parseAdifLog(std::string_view(data.constData(), static_cast<size_t>(data.size()))),
                                id, today.toString("yyyyMMdd").toStdString());
}

void MainWindow::warnExchange()
{
    status(seq_.contest() == ft8::Contest::EuVhf
                                 ? tr("EU VHF-hez 6 karakteres lokátor kell (Beállítások, Állomás).")
                                 : tr("A verseny saját adatai hiányoznak vagy hibásak (Beállítások, Állomás)."),
                             15000);
}

void MainWindow::applyContest()
{
    const auto c = static_cast<ft8::Contest>(settings_.contest);
    const bool changed = c != seq_.contest() || ownExchange() != appliedExchange_;
    appliedExchange_ = ownExchange();
    seq_.setExchange(appliedExchange_);
    seq_.setSerial(c == ft8::Contest::EuVhf ? settings_.vhfSerial : settings_.ruSerial);
    if (changed) {
        setTxEnabled(false);
        if (transmitting_)
            stopTransmission(false);
        seq_.reset();
        seq_.setContest(c);
    }
    if (c != ft8::Contest::None)
        houndCheck_->setChecked(false);   // a DXpedition is not a contest
    updateHoundAvailable();
    refreshDupes();
}

void MainWindow::updateHoundAvailable()
{
    houndCheck_->setEnabled(currentMode_ != "FT4" && settings_.contest == 0);
}

void MainWindow::setHound(bool on)
{
    if (on && !ft8::isStandardCallsign(settings_.myCall.toUpper().toStdString())) {
        QSignalBlocker b(houndCheck_);
        houndCheck_->setChecked(false);
        status(tr("A Hound mód csak szabványos saját hívójellel használható."), 10000);
        return;
    }
    setTxEnabled(false);
    if (transmitting_)
        stopTransmission(false);
    pendingFreeText_.clear();
    seq_.reset();
    seq_.setHound(on);
    houndFoxFreq_ = houndCallFreq_ = 0;
    cqBtn_->setEnabled(!on);
    refreshQsoPanel();
}

void MainWindow::say(const QString& text, bool urgent)
{
    if (headless_ || !settings_.speak || text.isEmpty())
        return;
    repeats_.said(text, utcNowMs());
    speech::announce(this, text, urgent);
}

void MainWindow::status(const QString& text, int ms)
{
    statusBar()->showMessage(text, ms);
    if (repeats_.fresh(text, utcNowMs()))
        say(text);
}

void MainWindow::readOut(const QString& text)
{
    if (focusWidget() != statusRead_)
        focusBeforeStatus_ = focusWidget();
    statusRead_->setText(text);
    statusRead_->setCursorPosition(0);
    statusRead_->show();
    statusHide_.start(30000);
    if (speech::canAnnounce())
        speech::announce(this, text, true);
    else
        statusRead_->setFocus();   // an older Qt: the reader speaks the focused field
}

// A screen reader's speech on the radio's sound card would be transmitted.
QString MainWindow::speechOutputWarning() const
{
    if (!readerInUse() || !speech::mayReachRadio(settings_.audioOut, audio_->defaultOutput()))
        return {};
    return tr("Figyelem: a rádió kimenete a rendszer alapértelmezett hangeszköze, ezért a képernyőolvasó "
              "beszéde adásba kerülhet. Legyen a hangszóró a rendszer alapértelmezett kimenete, a programban "
              "pedig válaszd ki a rádió hangkártyáját.");
}

void MainWindow::readStatus()
{
    const QString next = !pendingFreeText_.isEmpty() ? pendingFreeText_ : QString::fromStdString(seq_.currentMessage());
    readOut(speech::statusText({AdifLogger::bandFor(settings_.dialFreq), settings_.dialFreq, transmitting_, txEnabled_,
                                stepName(seq_.step()), next, meters_.alc, meters_.watts}));
}

void MainWindow::toggleScreenReaderMode()
{
    settings_.spokenList = !settings_.spokenList;
    settings_.save();
    bandProxy_->setSpoken(settings_.spokenList);
    qsoProxy_->setSpoken(settings_.spokenList);
    setupColumns(bandView_);
    setupColumns(qsoView_);
    readOut(settings_.spokenList
                ? tr("Szia! Bekapcsoltam a képernyőolvasó módot, segítek a program használatában. "
                     "F8: állapot, F6: CQ hívás, Escape: adás leállítása, F9: kikapcsolás.")
                      + (speechOutputWarning().isEmpty() ? QString() : " " + speechOutputWarning())
                : tr("Képernyőolvasó mód kikapcsolva"));
}

bool MainWindow::readerInUse() const { return settings_.spokenList || QAccessible::isActive(); }

// Said (also with announcements off) each time the output turns risky.
void MainWindow::checkSpeechOutput()
{
    const QString w = speechOutputWarning();
    if (headless_ || !outputRisk_.changed(!w.isEmpty()) || w.isEmpty())
        return;
    qWarning().noquote() << w;
    statusBar()->showMessage(w, 30000);
    speech::announce(this, w, true);
}

void MainWindow::setTxEnabled(bool on)
{
    if (on != txEnabled_)
        say(on ? tr("Adás engedélyezve") : tr("Adás letiltva"));
    txEnabled_ = on;
    if (txEnableBtn_->isChecked() != on) {
        QSignalBlocker b(txEnableBtn_);
        txEnableBtn_->setChecked(on);
    }
    sendUdpStatus();
}

void MainWindow::maybeStartTx(qint64 slotStartMs, double sec)
{
    const qint64 slot = slotStartMs / periodMs();
    if (transmitting_ || !txEnabled_ || txSlot_ == slot || sec > (isFt4() ? 1.0 : 2.0))
        return;
    const int wanted = txEven_->isChecked() ? 0 : 1;
    if (slotParity(slotStartMs) != wanted)
        return;
    QString msg;
    if (!pendingFreeText_.isEmpty())
        msg = pendingFreeText_;
    else if (seq_.wantsToTransmit())
        msg = QString::fromStdString(seq_.currentMessage());
    if (msg.isEmpty()) {
        setTxEnabled(false);
        return;
    }
    if (pendingFreeText_.isEmpty() && !ft8::validExchange(seq_.contest(), ownExchange())) {
        setTxEnabled(false);
        warnExchange();
        return;
    }
    if (seq_.hound()) {
        // DXpedition mode does not belong in the ordinary FT8 segments.
        for (const auto& p : kBands)
            if (std::abs(settings_.dialFreq - p.hz) < 3000) {
                status(tr("Hound módban a szokásos FT8 frekvencián nem adunk: hangolj a Fox frekvenciájára."),
                                         10000);
                setTxEnabled(false);
                return;
            }
        const auto step = pendingFreeText_.isEmpty() ? seq_.step() : ft8::QsoSequencer::Step::Idle;
        txSpin_->setValue(ft8::houndTxFreq(step, static_cast<int>(settings_.txFreq), houndFoxFreq_, seq_.retries(),
                                           QRandomGenerator::global()->generate()));
        if (step == ft8::QsoSequencer::Step::SendGrid)
            houndCallFreq_ = static_cast<int>(settings_.txFreq);
    }
    txSlot_ = slot;
    startTransmission(msg, std::max(0.0, ft8::kTxStartOffset - sec));
}

void MainWindow::startTransmission(const QString& message, double delaySec)
{
    auto payload = ft8::packMessage(message.toStdString(), &hashes_);
    if (!payload) {
        status(tr("Nem kódolható üzenet: %1").arg(message), 6000);
        setTxEnabled(false);
        return;
    }
    auto wave = isFt4() ? ft8::ft4::synthesize(ft8::ft4::payloadToTones(*payload), settings_.txFreq, audio_->playbackRate())
                        : ft8::synthesize(ft8::payloadToTones(*payload), settings_.txFreq, audio_->playbackRate());
    const int pad = static_cast<int>(delaySec * audio_->playbackRate());
    wave.insert(wave.begin(), pad, 0.0f);
    transmitting_ = true;
    say(tr("Adás: %1").arg(speech::plain(message)), true);
    meters_ = RigMeters();
    txDeadlineMs_ = utcNowMs() + periodMs() + 2000;
    currentTxMessage_ = message;
    rig_->setPtt(true);
    audio_->play(std::move(wave), static_cast<float>(std::pow(10.0, settings_.txLevelDb / 20.0)));

    DecodeRow r;
    r.slotUtc = QDateTime::fromMSecsSinceEpoch((utcNowMs() / periodMs()) * periodMs(), Qt::UTC);
    r.freq = settings_.txFreq;
    r.text = message;
    r.transmitted = true;
    model_->append({r});
    statusBar()->showMessage(tr("Adás: %1").arg(message));
    sendUdpStatus();
}

void MainWindow::stopTransmission(bool completed)
{
    audio_->stopPlayback();
    rig_->setPtt(false);
    txEndMs_ = utcNowMs();
    const bool wasTuning = tuning_;
    txDeadlineMs_ = 0;
    meters_ = RigMeters();
    if (transmitting_)
        say(tr("Adás vége"), true);
    transmitting_ = false;
    tuning_ = false;
    if (wasTuning) {
        QSignalBlocker b(tuneBtn_);
        tuneBtn_->setChecked(false);
    }
    if (completed && !wasTuning) {
        if (!pendingFreeText_.isEmpty() && currentTxMessage_ == pendingFreeText_) {
            pendingFreeText_.clear();
            if (!seq_.wantsToTransmit())
                setTxEnabled(false);
        } else {
            const auto res = seq_.onTransmitted();
            if (res.logQso)
                logQso();
            if (!seq_.wantsToTransmit())
                setTxEnabled(false);
        }
    }
    statusBar()->clearMessage();
    refreshQsoPanel();
    sendUdpStatus();
}

void MainWindow::toggleTune(bool on)
{
    if (on) {
        if (transmitting_)
            stopTransmission(false);
        tuning_ = true;
        transmitting_ = true;
        txDeadlineMs_ = utcNowMs() + 12000;
        say(tr("Hangolás: adásban"), true);
        meters_ = RigMeters();
        // 10 s steady carrier at the TX audio frequency.
        const int n = 10 * audio_->playbackRate();
        std::vector<float> w(n);
        for (int i = 0; i < n; ++i)
            w[i] = static_cast<float>(std::sin(2.0 * M_PI * (settings_.txFreq + 25) * i / audio_->playbackRate()));
        rig_->setPtt(true);
        audio_->play(std::move(w), static_cast<float>(std::pow(10.0, settings_.txLevelDb / 20.0)));
        connect(audio_, &AudioEngine::playbackFinished, this, [this] {
            if (tuning_)
                stopTransmission(false);
        }, Qt::SingleShotConnection);
    } else if (tuning_) {
        stopTransmission(false);
    }
}

void MainWindow::pickClearTxFrequency()
{
    const int wanted = txEven_->isChecked() ? 0 : 1;
    // Tone-0 frequencies of stations that transmit in the same period as we do.
    std::vector<int> occ;
    const qint64 since = utcNowMs() - 120000;
    for (const auto& h : heard_)
        if (h.slotMs >= since && slotParity(h.slotMs) == wanted)
            occ.push_back(h.freq);
    const auto f = ft8::findClearFrequency(occ, settings_.txFreq, static_cast<int>(settings_.decoderMinFreq),
                                           static_cast<int>(settings_.decoderMaxFreq), 10,
                                           isFt4() ? ft8::kFt4SignalWidthHz : ft8::kSignalWidthHz);
    if (!f) {
        status(tr("Nincs elég széles szabad hely a sávban."), 6000);
        return;
    }
    holdTx_->setChecked(true);
    txSpin_->setValue(*f);
    checkTxCollision();
    status(tr("TX frekvencia: %1 Hz (szabad hely, rögzítve)").arg(*f), 6000);
}

void MainWindow::checkTxCollision()
{
    // Only the most recent slot of our own period counts: that is who we
    // would be talking over next time.
    const int wanted = txEven_->isChecked() ? 0 : 1;
    qint64 last = -1;
    for (const auto& h : heard_)
        if (slotParity(h.slotMs) == wanted)
            last = std::max(last, h.slotMs);
    QStringList who;
    if (last >= 0)
        for (const auto& h : heard_)
            if (h.slotMs == last && ft8::overlaps(settings_.txFreq, h.freq, 10, isFt4() ? ft8::kFt4SignalWidthHz : ft8::kSignalWidthHz))
                who << QString("%1 Hz: %2").arg(h.freq).arg(h.text);
    if (who.isEmpty()) {
        setStyleState(txSpin_, "state", "");
        txSpin_->setToolTip(QString());
        return;
    }
    setStyleState(txSpin_, "state", "bad");
    txSpin_->setToolTip(tr("Valaki a TX frekvenciádon ad a te periódusodban:\n%1\nA „Szabad hely” gomb arrébb tesz.")
                            .arg(who.join("\n")));
    status(tr("Foglalt a TX frekvencia (%1) – „Szabad hely” gomb").arg(speech::plain(who.first())), 8000);
}

void MainWindow::openTxLevelWizard()
{
    // No scheduled transmission may start while the wizard owns the transmitter.
    setTxEnabled(false);
    if (transmitting_)
        stopTransmission(false);
    transmitting_ = true;
    tuning_ = true;
    TxLevelWizard dlg(audio_, rig_, settings_.txFreq, settings_.txLevelDb, this);
    // The wizard keys the radio itself: that is announced too.
    speech::Edge keyed;
    const auto ptt = connect(rig_, &RigControl::pttChanged, &dlg, [this, &keyed](bool on) {
        if (keyed.changed(on))
            say(on ? tr("Adás: adásban") : tr("Adás vége"), true);
    });
    connect(&dlg, &TxLevelWizard::told, this, [this](const QString& text) { say(text); });
    say(dlg.statusMessage());
    const bool ok = dlg.exec() == QDialog::Accepted;
    disconnect(ptt);
    disconnect(&dlg, &TxLevelWizard::told, this, nullptr);
    if (keyed.on)   // closing unkeys the rig, but its answer comes too late
        say(tr("Adás vége"), true);
    transmitting_ = false;
    tuning_ = false;
    if (ok) {
        txLevel_->setValue(static_cast<int>(std::lround(dlg.levelDb() * 10)));
        settings_.save();
        status(tr("Adási szint beállítva: %1").arg(txLevelLabel_->text()), 6000);
    }
}

void MainWindow::logQso()
{
    QsoRecord q;
    q.call = QString::fromStdString(seq_.dxCall());
    q.grid = QString::fromStdString(seq_.dxGrid());
    q.rstSent = QString::fromStdString(ft8::QsoSequencer::formatReport(seq_.reportSent()));
    q.rstRcvd = QString::fromStdString(seq_.reportReceived());
    q.myCall = settings_.myCall;
    q.myGrid = settings_.myGrid;
    q.on = qsoStart_.isValid() ? qsoStart_ : QDateTime::currentDateTimeUtc();
    q.off = QDateTime::currentDateTimeUtc();
    q.freqHz = settings_.dialFreq + settings_.txFreq;
    q.mode = settings_.mode;
    q.contestId = QString::fromStdString(ft8::contestId(seq_.contest(), q.on.toUTC().date().month()));
    // Field Day and the Roundup: the exchange is logged in its own fields. A station
    // outside the contest sends a plain report, which stays as it is.
    const QString got = QString::fromStdString(seq_.reportReceived());
    bool usedSerial = false;
    if (got.contains(' ')) {
        const QString sent = QString::fromStdString(seq_.exchangeSent());
        if (seq_.contest() == ft8::Contest::FieldDay) {
            q.rstSent.clear();
            q.rstRcvd.clear();
            q.stxString = sent;
            q.srxString = got;
            q.fdClass = got.section(' ', 0, 0);
            q.arrlSect = got.section(' ', 1);
        } else if (seq_.contest() == ft8::Contest::EuVhf) {
            // "570123 IO91NP": report, serial; the grid goes in the grid fields.
            q.rstSent = sent.left(2);
            q.stx = QString::number(sent.mid(2, 4).toInt());
            q.rstRcvd = got.left(2);
            q.srx = QString::number(got.mid(2, 4).toInt());
            usedSerial = true;
        } else {
            auto split = [](const QString& exchange, QString& rst, QString& number, QString& text) {
                rst = exchange.section(' ', 0, 0);
                const QString rest = exchange.section(' ', 1);
                bool isNumber = false;
                const int n = rest.toInt(&isNumber);
                if (isNumber)
                    number = QString::number(n);
                else
                    text = rest;
            };
            split(sent, q.rstSent, q.stx, q.stxString);
            split(got, q.rstRcvd, q.srx, q.srxString);
            usedSerial = !q.stx.isEmpty();
        }
    }
    QString adif;
    if (logger_.append(q, &adif)) {
        if (usedSerial) {
            const bool vhf = seq_.contest() == ft8::Contest::EuVhf;
            int& serial = vhf ? settings_.vhfSerial : settings_.ruSerial;
            serial = serial % (vhf ? 2047 : 7999) + 1;
            settings_.save();
            seq_.setSerial(serial);
        }
        if (!q.contestId.isEmpty())
            dupes_.insert(ft8::dupeKey(q.call.toStdString(), AdifLogger::bandFor(q.freqHz).toStdString()));
        refreshRecentLog();
        worked_.add(q.call.toStdString(), AdifLogger::bandFor(q.freqHz).toStdString(), q.grid.toStdString(), cty_);
        model_->updateAlerts([this](const DecodeRow& r) {
            const auto pm = ft8::parseMessage(r.text.toStdString());
            if (r.transmitted || !pm.valid || pm.from.empty())
                return 0;
            return alertFor(pm.from, ft8::isGrid4(pm.extra) ? pm.extra : std::string());
        });
        if (logWin_)
            logWin_->refreshFromFile();
        status(tr("QSO naplózva: %1 (%2)").arg(q.call, AdifLogger::bandFor(q.freqHz)), 10000);
        udp_->sendQsoLogged(q.off, q.call, q.grid, static_cast<quint64>(settings_.dialFreq), q.rstSent, q.rstRcvd,
                            q.on, q.myCall, q.myGrid);
        udp_->sendLoggedAdif(adif);
        qsl_->submit(adif);
    } else {
        notice(tr("Naplózási hiba"), tr("Nem sikerült írni: %1").arg(logger_.path()));
    }
}

void MainWindow::openLog()
{
    if (!logWin_) {
        logWin_ = new LogWindow(logger_.path(), &cty_, this);
        connect(logWin_, &LogWindow::logSaved, this, [this] {
            // Edits and deletions change what counts as worked before.
            rebuildWorked();
            refreshDupes();
            model_->updateAlerts([this](const DecodeRow& r) {
                const auto pm = ft8::parseMessage(r.text.toStdString());
                if (r.transmitted || !pm.valid || pm.from.empty())
                    return 0;
                return alertFor(pm.from, ft8::isGrid4(pm.extra) ? pm.extra : std::string());
            });
        });
    } else {
        logWin_->refreshFromFile();
    }
    QFont f(faceplate::lcdFamily());
    f.setStyleHint(QFont::Monospace);
    f.setPointSize(settings_.decodeFontPt);
    logWin_->setTableFont(f);
    logWin_->show();
    logWin_->raise();
    logWin_->activateWindow();
}

void MainWindow::openTimeSync()
{
    if (!timeSyncWin_)
        timeSyncWin_ = new TimeSyncWindow(timeSync_, this);
    timeSyncWin_->show();
    timeSyncWin_->raise();
    timeSyncWin_->activateWindow();
}

void MainWindow::updateClockState()
{
    using L = ft8::ClockLevel;
    const auto v = timeSync_->verdict();
    lampClock_->setState(v.level == L::Ok ? Lamp::State::Ok
                         : v.level == L::Warn ? Lamp::State::Warn
                         : v.level == L::Bad  ? Lamp::State::Bad
                                              : Lamp::State::Off);
    lampClock_->setStatusText(timeSync_->summary());
    const auto& dt = timeSync_->inputs().dt;
    if (dt.count >= 5) {
        const double a = std::fabs(dt.median);
        dtLabel_->setText(QString::asprintf("DT %+.2f s", dt.median));
        setStyleState(dtLabel_, "state", a > 1.0 ? "bad" : a > 0.5 ? "warn" : "");
    } else {
        dtLabel_->clear();
        setStyleState(dtLabel_, "state", "");
    }
    // Say it once when the clock goes bad, not on every check.
    if (v.level == L::Bad && lastClockLevel_ != static_cast<int>(L::Bad)) {
        const QString amount = v.clockErrorMs ? TimeSync::formatMs(*v.clockErrorMs) : QString::asprintf("DT %+.2f s", dt.median);
        status(tr("Figyelem: a rendszeróra eltér (%1)! FT8-hoz ±0,1 s pontosság kell. "
                                    "Részletek: kattints az Óra lámpára.").arg(amount),
                                 30000);
        qWarning().noquote() << "Clock check:" << timeSync_->summary().replace('\n', "; ");
    }
    lastClockLevel_ = static_cast<int>(v.level);
}

void MainWindow::openMap()
{
    openMapWindow(true);
}

void MainWindow::openMapWindow(bool show)
{
    if (!mapWin_) {
        mapWin_ = new MapWindow(this);
        connect(mapWin_->map(), &MapWidget::stationActivated, this, [this](const QString& call) {
            const auto it = stations_.constFind(call);
            if (it != stations_.constEnd())
                pickDecode(it->row);
        });
        connect(mapWin_, &MapWindow::clearRequested, this, &MainWindow::clearMap);
    }
    if (!show)
        return;
    mapWin_->show();
    updateMap();
    mapWin_->raise();
    mapWin_->activateWindow();
}

// Forget the stations heard so far; the partner of a QSO in progress stays.
void MainWindow::clearMap()
{
    const QString dx = QString::fromStdString(seq_.dxCall());
    const int before = stations_.size();
    for (auto it = stations_.begin(); it != stations_.end();)
        it = (!dx.isEmpty() && it.key() == dx) ? std::next(it) : stations_.erase(it);
    if (mapWin_)
        mapWin_->hideClearOffer();
    updateMap();
    status(tr("Térkép törölve (%1 állomás).").arg(before - stations_.size()), 5000);
}

void MainWindow::updateMap()
{
    if (!mapWin_ || !mapWin_->isVisible())
        return;
    auto* map = mapWin_->map();
    map->setHome(settings_.myGrid);
    const QString dx = QString::fromStdString(seq_.dxCall());
    const std::string me = settings_.myCall.toUpper().toStdString();
    QVector<MapStation> list;
    list.reserve(stations_.size());
    for (auto it = stations_.cbegin(); it != stations_.cend(); ++it) {
        MapStation m;
        m.call = it.key();
        m.grid = it->grid;
        if (m.call == dx && m.grid.isEmpty())
            m.grid = QString::fromStdString(seq_.dxGrid());
        if (m.grid.isEmpty())
            continue;
        const auto pm = ft8::parseMessage(it->row.text.toStdString());
        m.snr = it->row.snr;
        m.lastMs = it->row.slotUtc.toMSecsSinceEpoch();
        m.cq = pm.cq;
        m.toMe = !me.empty() && pm.to == me;
        m.partner = !dx.isEmpty() && m.call == dx;
        m.lastText = it->row.text;
        list.push_back(m);
    }
    map->setStations(list);
}

void MainWindow::refreshQsoPanel()
{
    updateMap();
    const QString dx = QString::fromStdString(seq_.dxCall());
    if (!dxCallEdit_->hasFocus())
        dxCallEdit_->setText(dx);
    QString info;
    if (!dx.isEmpty()) {
        const QString c = countryOf(dx.toStdString());
        if (!c.isEmpty())
            info += c + "  ";
    }
    if (!seq_.dxGrid().empty())
        info += tr("Lokátor: %1  ").arg(QString::fromStdString(seq_.dxGrid()));
    const QString exchange = QString::fromStdString(seq_.exchangeSent());
    if (!dx.isEmpty() && !exchange.isEmpty())
        info += tr("Adott csere: %1  ").arg(exchange);
    else if (!dx.isEmpty())
        info += tr("Adott riport: %1  ").arg(QString::fromStdString(ft8::QsoSequencer::formatReport(seq_.reportSent())));
    if (!seq_.reportReceived().empty())
        info += tr("Kapott: %1").arg(QString::fromStdString(seq_.reportReceived()));
    if (!dx.isEmpty() && dupes_.count(ft8::dupeKey(dx.toStdString(),
                                                   AdifLogger::bandFor(settings_.dialFreq).toStdString())))
        info += tr("  · duplikát ebben a versenyben");
    else if (!dx.isEmpty() && logger_.workedBefore(dx, AdifLogger::bandFor(settings_.dialFreq)))
        info += tr("  · már dolgoztunk ezen a sávon");
    dxInfo_->setText(info);
    const QString next = !pendingFreeText_.isEmpty() ? pendingFreeText_ : QString::fromStdString(seq_.currentMessage());
    nextMsgLabel_->setText(next.isEmpty() ? tr("—") : next);
    {
        using S = ft8::QsoSequencer::Step;
        const S st = seq_.step();
        const int idx = st == S::CallingCq ? 0 : st == S::SendGrid ? 1 : st == S::SendReport ? 2
                      : st == S::SendRReport ? 3 : st == S::SendRR73 ? 4 : st == S::Send73 ? 5 : -1;
        stepLeds_->setProgress(st == S::Done ? 6 : std::max(0, idx), idx);
    }
    stepLabel_->setText(stepName(seq_.step()) +
                        (seq_.retries() > 0 ? tr(" (%1. ismétlés)").arg(seq_.retries()) : QString()));
}

void MainWindow::sendUdpStatus()
{
    UdpStatus s;
    s.dialFreq = static_cast<quint64>(settings_.dialFreq);
    s.dxCall = QString::fromStdString(seq_.dxCall());
    s.dxGrid = QString::fromStdString(seq_.dxGrid());
    s.report = seq_.dxCall().empty() ? QString() : QString::fromStdString(ft8::QsoSequencer::formatReport(seq_.reportSent()));
    s.myCall = settings_.myCall;
    s.myGrid = settings_.myGrid;
    s.txEnabled = txEnabled_;
    s.transmitting = transmitting_;
    s.decoding = decoding_;
    s.rxDf = static_cast<quint32>(settings_.rxFreq);
    s.txDf = static_cast<quint32>(settings_.txFreq);
    s.txMessage = currentTxMessage_;
    udp_->sendStatus(s);
}

void MainWindow::fillRadioMenu(QMenu* menu)
{
    menu->clear();
    const bool idle = !transmitting_;
    auto* group = new QActionGroup(menu);
    for (int i = 0; i < settings_.profiles.size(); ++i) {
        QString label = settings_.profiles[i].name;
        QAction* a = menu->addAction(label.replace("&", "&&"));
        a->setCheckable(true);
        a->setChecked(i == settings_.activeProfile);
        a->setEnabled(idle);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] {
            if (transmitting_ || i == settings_.activeProfile)
                return;
            settings_.selectProfile(i);
            useProfile();
        });
    }
    menu->addSeparator();
    // Asks for a name until it is accepted or the operator cancels.
    auto askName = [this](const QString& title, const QString& initial, auto accept) {
        QString name = initial;
        for (;;) {
            bool ok = false;
            name = QInputDialog::getText(this, title, tr("A profil neve:"), QLineEdit::Normal, name, &ok);
            if (!ok)
                return false;
            if (accept(name))
                return true;
            QMessageBox::warning(this, title, tr("A név üres, vagy már van ilyen profil."));
        }
    };
    menu->addAction(tr("Új profil a mostani beállításokból…"), this, [this, askName] {
        if (askName(tr("Új profil"), QString(), [this](const QString& n) { return settings_.addProfile(n); }))
            settings_.save();
    })->setEnabled(idle);
    menu->addAction(tr("Profil átnevezése…"), this, [this, askName] {
        const int i = settings_.activeProfile;
        if (askName(tr("Profil átnevezése"), settings_.profiles[i].name,
                    [this, i](const QString& n) { return settings_.renameProfile(i, n); }))
            settings_.save();
    })->setEnabled(idle);
    menu->addAction(tr("Profil törlése…"), this, [this] {
        const int i = settings_.activeProfile;
        if (QMessageBox::question(this, tr("Profil törlése"),
                                  tr("Törlöd a(z) „%1” profilt?").arg(settings_.profiles[i].name)) != QMessageBox::Yes)
            return;
        settings_.removeProfile(i);
        useProfile();
    })->setEnabled(idle && settings_.profiles.size() > 1);
}

// Not modal: the answer may arrive while transmitting, and Halt and Esc must work.
QMessageBox* MainWindow::updateBox(const QString& text)
{
    auto* box = new QMessageBox(QMessageBox::Information, tr("Frissítés keresése"), text, QMessageBox::NoButton, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setModal(false);
    return box;
}

void MainWindow::setUpUpdateCheck()
{
    updateButton_ = new QPushButton(this);
    updateButton_->setFlat(true);
    updateButton_->setAutoDefault(true);   // Enter works too
    updateButton_->setCursor(Qt::PointingHandCursor);
    updateButton_->hide();
    statusBar()->addPermanentWidget(updateButton_);
    connect(updateButton_, &QPushButton::clicked, this,
            [this] { QDesktopServices::openUrl(QUrl(updateButton_->toolTip())); });

    updates_ = new UpdateCheck(FT8NEXT_VERSION,
                               QUrl("https://api.github.com/repos/hg0mv/ft8-next/releases/latest"), this);
    connect(updates_, &UpdateCheck::cleared, updateButton_, &QWidget::hide);
    connect(updates_, &UpdateCheck::found, this, [this](const QString& version, const QUrl& url, bool asked) {
        updateButton_->setText(tr("Új verzió: %1 – letöltés").arg(version));
        updateButton_->setToolTip(url.toString());
        updateButton_->show();
        if (headless_) {
            qInfo().noquote() << tr("Új verzió érhető el: %1").arg(version) << url.toString();
        } else if (asked) {
            auto* box = updateBox(tr("Új verzió érhető el: %1").arg(version));
            auto* open = box->addButton(tr("Letöltési oldal megnyitása"), QMessageBox::AcceptRole);
            box->addButton(tr("Bezárás"), QMessageBox::RejectRole);
            connect(open, &QPushButton::clicked, this, [url] { QDesktopServices::openUrl(url); });
            box->show();
        } else if (updateSaid_ != version) {
            // Spoken only: the status bar may be holding a warning, and the button says it.
            say(tr("Új verzió érhető el: %1").arg(version));
        }
        updateSaid_ = version;
    });
    connect(updates_, &UpdateCheck::upToDate, this, [this] {
        updateButton_->hide();
        updateBox(tr("A legfrissebb verziót használod."))->show();
    });
    connect(updates_, &UpdateCheck::failed, this, [this](const QString& why) {
        updateBox(tr("Nem sikerült az ellenőrzés: %1").arg(why))->show();
    });
    // Not during start-up: the window and the radio come first.
    QTimer::singleShot(5000, this, [this] { updates_->setAutomatic(settings_.checkUpdates); });
}

void MainWindow::useProfile()
{
    setTxEnabled(false);   // never start transmitting on a radio just switched to
    settings_.save();
    applySettings(true);
    status(tr("Rádióprofil: %1").arg(settings_.profiles[settings_.activeProfile].name), 6000);
    checkSpeechOutput();
}

void MainWindow::openSettings()
{
    SettingsDialog dlg(settings_, audio_, rig_, this);
    const int serialAtOpen = settings_.ruSerial, vhfSerialAtOpen = settings_.vhfSerial;
    if (dlg.exec() != QDialog::Accepted) {
        if (dlg.rigTested())
            rig_->open(settings_.rig);   // back to the saved settings
        return;
    }
    const AppSettings old = settings_;
    settings_ = dlg.result();
    if (settings_.ruSerial == serialAtOpen)   // a QSO may have been logged meanwhile
        settings_.ruSerial = old.ruSerial;
    if (settings_.webPort != old.webPort || settings_.webPasswordHash != old.webPasswordHash)
        settings_.saveWeb();
    if (settings_.vhfSerial == vhfSerialAtOpen)
        settings_.vhfSerial = old.vhfSerial;
    settings_.save();
    const bool devices = old.audioIn != settings_.audioIn || old.audioOut != settings_.audioOut ||
                         old.rig != settings_.rig || dlg.rigTested();
    applyTheme();
    applySettings(devices);
    if (const QString w = speechOutputWarning(); !w.isEmpty())
        notice(tr("Hangkimenet"), w);
    lotw_->setEnabled(settings_.lotwMark);
    if (old.checkUpdates != settings_.checkUpdates)
        updates_->setAutomatic(settings_.checkUpdates);
    if (old.extraLogs != settings_.extraLogs)
        rebuildWorked();
    model_->updateAlerts([this](const DecodeRow& r) {
        const auto pm = ft8::parseMessage(r.text.toStdString());
        if (r.transmitted || !pm.valid || pm.from.empty() || pm.from.front() == '<')
            return 0;
        return alertFor(pm.from, ft8::isGrid4(pm.extra) ? pm.extra : std::string());
    });
}

void MainWindow::openWav()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("WAV fájlok dekódolása"), QString(),
                                                            tr("WAV fájlok (*.wav)"));
    for (const QString& f : files)
        decodeFile(f);
}

void MainWindow::saveLastSlot()
{
    if (!lastSlotAudio_ || lastSlotAudio_->empty()) {
        status(tr("Még nincs rögzített vételi szelet."), 6000);
        return;
    }
    const QString name = QDateTime::fromMSecsSinceEpoch(lastSlotStartMs_, Qt::UTC).toString("yyMMdd_HHmmss") + ".wav";
    const QString path = QFileDialog::getSaveFileName(this, tr("Vételi szelet mentése"), name, tr("WAV fájlok (*.wav)"));
    if (path.isEmpty())
        return;
    if (ft8::writeWav16(path.toStdString(), *lastSlotAudio_, ft8::kSampleRate))
        status(tr("Mentve: %1").arg(path), 8000);
    else
        status(tr("Nem sikerült menteni: %1").arg(path), 8000);
}

void MainWindow::decodeFile(const QString& path)
{
    ft8::WavData w;
    std::string err;
    if (!ft8::readWav(path.toStdString(), w, &err)) {
        status(tr("%1: %2").arg(path, QString::fromStdString(err)), 8000);
        return;
    }
    const auto audio = ft8::resample(w.samples, w.sampleRate, ft8::kSampleRate);
    const auto res = runDecoder(audio.data(), static_cast<int>(audio.size()));
    // Use the file's slot time if the name looks like WSJT-X style "YYMMDD_HHMMSS.wav".
    QDateTime t = QDateTime::fromString(QFileInfo(path).completeBaseName().right(13), "yyMMdd_HHmmss");
    if (t.isValid()) {
        t = t.addYears(100);
        t.setTimeSpec(Qt::UTC);
    } else {
        t = QDateTime::fromMSecsSinceEpoch((utcNowMs() / periodMs()) * periodMs(), Qt::UTC);
    }
    handleDecodes(t.toMSecsSinceEpoch(), res, false);
    status(tr("%1: %2 dekód").arg(QFileInfo(path).fileName()).arg(res.size()), 8000);
}

void MainWindow::keyPressEvent(QKeyEvent* e)
{
    switch (e->key()) {
    case Qt::Key_Escape:
        haltBtn_->click();
        if (statusRead_->hasFocus()) {   // back to where F8 was pressed
            if (focusBeforeStatus_)
                focusBeforeStatus_->setFocus();
            statusRead_->hide();
        }
        return;
    case Qt::Key_F6: cqBtn_->click(); return;
    case Qt::Key_F8: readStatus(); return;
    case Qt::Key_F9: toggleScreenReaderMode(); return;
    case Qt::Key_F4:
        seq_.reset();
        pendingFreeText_.clear();
        refreshQsoPanel();
        return;
    default: QMainWindow::keyPressEvent(e);
    }
}

void MainWindow::closeEvent(QCloseEvent* e)
{
    // Unsaved log edits: let the user save, discard or stay.
    if (logWin_ && logWin_->isModified() && !logWin_->close()) {
        e->ignore();
        return;
    }
    // Ask before quitting; Cancel is the default, so a stray Enter or Esc stays.
    QMessageBox box(QMessageBox::Question, tr("Kilépés"), QString(), QMessageBox::NoButton, this);
    box.setText(transmitting_ || seq_.wantsToTransmit() ? tr("Adás vagy QSO van folyamatban. Biztosan kilépsz?")
                                                        : tr("Biztosan kilépsz?"));
    auto* quit = box.addButton(tr("Kilépés"), QMessageBox::AcceptRole);
    auto* cancel = box.addButton(tr("Mégse"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() != quit) {
        e->ignore();
        return;
    }
    shutdown();
    e->accept();
}

void MainWindow::shutdown()
{
    setTxEnabled(false);
    if (transmitting_)
        stopTransmission(false);
    settings_.save();
    psk_->flush();
}

void MainWindow::refreshRecentLog()
{
    recentLog_ = {};
    QFile f(logger_.path());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QByteArray data = f.readAll();
    const auto log = ft8::parseAdifLog(std::string_view(data.constData(), static_cast<size_t>(data.size())));
    for (size_t i = log.qsos.size(); i > 0 && recentLog_.size() < 10; --i) {
        const auto& q = log.qsos[i - 1];
        auto get = [&q](const char* name) { return QString::fromStdString(q.get(name)); };
        recentLog_.append(QJsonObject{{"date", get("QSO_DATE")},
                                      {"time", get("TIME_ON")},
                                      {"call", get("CALL")},
                                      {"band", get("BAND")},
                                      {"sent", get("RST_SENT")},
                                      {"rcvd", get("RST_RCVD")}});
    }
}

QJsonObject MainWindow::webState() const
{
    QJsonArray rows, bands;
    for (int i = std::max(0, model_->rowCount() - 100); i < model_->rowCount(); ++i) {
        const DecodeRow& r = model_->row(i);
        rows.append(QJsonObject{{"id", static_cast<qint64>(r.id)},
                                {"time", r.slotUtc.toString("HHmmss")},
                                {"snr", r.snr},
                                {"freq", r.freq},
                                {"text", r.text},
                                {"country", r.country},
                                {"tag", DecodeTableModel::alertName(r.alert)},
                                {"dupe", r.alert == DecodeTableModel::kDupe},
                                {"cq", r.isCq},
                                {"toMe", r.toMe},
                                {"tx", r.transmitted}});
    }
    for (int i = 0; i < bandCombo_->count(); ++i)
        bands.append(bandCombo_->itemText(i));
    const QString next = !pendingFreeText_.isEmpty() ? pendingFreeText_ : QString::fromStdString(seq_.currentMessage());
    return {{"call", settings_.myCall},
            {"mode", settings_.mode},
            {"band", bandCombo_->currentIndex() >= 0 ? bandCombo_->currentText() : QString()},
            {"bands", bands},
            {"dialHz", settings_.dialFreq},
            {"txEnabled", txEnabled_},
            {"transmitting", transmitting_},
            {"step", stepName(seq_.step())},
            {"dxCall", QString::fromStdString(seq_.dxCall())},
            {"nextMessage", next},
            {"info", dxInfo_->text()},
            {"status", statusBar()->currentMessage()},
            {"rows", rows},
            {"log", recentLog_}};
}

QString MainWindow::webCommand(const QString& name, const QJsonObject& args)
{
    if (name == "pick") {
        const auto id = static_cast<quint64>(args.value("id").toDouble());
        // The text must match too: the list may have moved under the finger.
        for (int i = model_->rowCount() - 1; i >= 0; --i) {
            const DecodeRow& r = model_->row(i);
            if (r.id == id && r.text == args.value("text").toString() && !r.transmitted) {
                pickDecode(DecodeRow(r));
                return {};
            }
        }
        return tr("A lista közben megváltozott: válaszd ki újra.");
    }
    if (name == "cq") {
        cqBtn_->click();
        return {};
    }
    if (name == "tx" && args.value("on").isBool()) {
        setTxEnabled(args.value("on").toBool());
        return {};
    }
    if (name == "halt") {
        haltBtn_->click();
        return {};
    }
    if (name == "band") {
        const int i = bandCombo_->findText(args.value("name").toString());
        if (i < 0)
            return tr("Ismeretlen sáv.");
        haltBtn_->click();   // never carry a transmission over to another band
        setDialFrequency(bandCombo_->itemData(i).toDouble(), true);
        return {};
    }
    if (name == "mode") {
        const QString m = args.value("name").toString();
        if (m != "FT8" && m != "FT4")
            return tr("Ismeretlen mód.");
        setMode(m, true);
        return {};
    }
    return tr("Ismeretlen parancs.");
}

void MainWindow::notice(const QString& title, const QString& text)
{
    if (headless_)
        qWarning("%s: %s", qPrintable(title), qPrintable(text));
    else
        QMessageBox::warning(this, title, text);
}
