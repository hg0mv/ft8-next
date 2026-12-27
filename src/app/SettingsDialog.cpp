// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsDialog.h"
#include "Speech.h"
#include "WebAuth.h"
#include <QMessageBox>
#include "core/qso.hpp"
#include "QslUploader.h"
#include "Translator.h"
#include "audio/AudioEngine.h"
#include "rig/RigControl.h"
#include "core/usbtopo.hpp"
#include "platform/SerialLine.h"

#include <QFileInfo>

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLocale>
#include <QSignalBlocker>
#include <QTimer>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabWidget>
#include <QHBoxLayout>
#include <QDir>
#include <QFileDialog>
#include <QListWidget>
#include <QVBoxLayout>

namespace {

// Long entries (by-id port names, rig models) must not force the dialog wider.
QComboBox* makeCombo()
{
    auto* c = new QComboBox;
    c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    c->setMinimumContentsLength(16);
    return c;
}

} // namespace

SettingsDialog::SettingsDialog(const AppSettings& s, AudioEngine* audio, RigControl* rig, QWidget* parent)
    : QDialog(parent), s_(s), audio_(audio), rig_(rig)
{
    setWindowTitle(tr("Beállítások"));
    auto* tabs = new QTabWidget;

    // Station
    auto* st = new QWidget;
    auto* stf = new QFormLayout(st);
    call_ = new QLineEdit(s.myCall);
    call_->setValidator(new QRegularExpressionValidator(QRegularExpression("[A-Za-z0-9/]{3,11}"), call_));
    grid_ = new QLineEdit(s.myGrid);
    grid_->setValidator(new QRegularExpressionValidator(QRegularExpression("[A-Ra-r]{2}[0-9]{2}([A-Xa-x]{2})?"), grid_));
    stf->addRow(tr("Hívójel:"), call_);
    stf->addRow(tr("Lokátor (4 vagy 6 karakter):"), grid_);
    retries_ = new QSpinBox;
    retries_->setRange(1, 20);
    retries_->setValue(s.maxRetries);
    stf->addRow(tr("Ismétlések válasz nélkül:"), retries_);
    contest_ = new QComboBox;
    contest_->addItems({tr("Nincs verseny"), "NA VHF", "WW Digi", "ARRL Digi", "ARRL Field Day",
                        "FT Roundup", "EU VHF"});   // order of ft8::Contest
    contest_->setCurrentIndex(s.contest);
    contest_->setToolTip(tr("Versenyben a csere és a CQ is a kiválasztott versenynek megfelelő."));
    stf->addRow(tr("Verseny:"), contest_);
    fdClass_ = new QLineEdit(s.fdClass);
    fdClass_->setValidator(new QRegularExpressionValidator(QRegularExpression("[0-9]{1,2}[A-Fa-f]"), fdClass_));
    fdClass_->setToolTip(tr("Az adók száma és az osztály betűje, például 1D."));
    stf->addRow(tr("Field Day osztály:"), fdClass_);
    fdSection_ = new QLineEdit(s.fdSection);
    fdSection_->setMaxLength(3);
    fdSection_->setToolTip(tr("ARRL/RAC szekció; az USA-n és Kanadán kívül DX."));
    stf->addRow(tr("Field Day szekció:"), fdSection_);
    ruState_ = new QLineEdit(s.ruState);
    ruState_->setMaxLength(3);
    ruState_->setToolTip(tr("USA állam vagy kanadai tartomány. Máshonnan hagyd üresen: akkor sorszámot küld."));
    stf->addRow(tr("Állam vagy tartomány:"), ruState_);
    ruSerial_ = new QSpinBox;
    ruSerial_->setRange(1, 7999);
    ruSerial_->setValue(s.ruSerial);
    stf->addRow(tr("Következő sorszám:"), ruSerial_);
    vhfSerial_ = new QSpinBox;
    vhfSerial_->setRange(1, 2047);
    vhfSerial_->setValue(s.vhfSerial);
    vhfSerial_->setToolTip(tr("EU VHF-ben a saját lokátorodból mind a 6 karakter kell."));
    stf->addRow(tr("Következő sorszám:"), vhfSerial_);
    // Only the fields of the chosen contest are shown.
    auto showExchange = [this, stf](int i) {
        const auto contest = static_cast<ft8::Contest>(i);
        const std::pair<QWidget*, ft8::Contest> rows[] = {{fdClass_, ft8::Contest::FieldDay},
                                                          {fdSection_, ft8::Contest::FieldDay},
                                                          {ruState_, ft8::Contest::Roundup},
                                                          {ruSerial_, ft8::Contest::Roundup},
                                                          {vhfSerial_, ft8::Contest::EuVhf}};
        for (const auto& [w, c] : rows) {
            w->setVisible(contest == c);
            stf->labelForField(w)->setVisible(contest == c);
        }
    };
    showExchange(s.contest);
    connect(contest_, &QComboBox::currentIndexChanged, this, showExchange);
    ap_ = new QCheckBox(tr("AP dekódolás (a priori)"));
    ap_->setChecked(s.apDecoding);
    stf->addRow(QString(), ap_);
    auto* apHelp = new QLabel(tr("A gyenge jeleknél előre feltételezi a várható részt (CQ, a saját hívójeled, a QSO "
                                 "partnered hívójele), így 1–2 dB-lel gyengébb válaszokat is kibont. Az így kapott "
                                 "sorok mellett „AP” jelzés áll; ritkán tévesek lehetnek."));
    apHelp->setWordWrap(true);
    stf->addRow(QString(), apHelp);
    tabs->addTab(scrollable(st), tr("Állomás"));

    // Audio
    auto* au = new QWidget;
    auto* auf = new QFormLayout(au);
    audioIn_ = makeCombo();
    audioOut_ = makeCombo();
    audioOut_->setAccessibleDescription(tr("A rádió hangkártyája, ne a rendszer alapértelmezett kimenete."));
    auf->addRow(tr("Bemenet (rádióból):"), audioIn_);
    auf->addRow(tr("Kimenet (rádióba):"), audioOut_);
    auto* pairBtn = new QPushButton(tr("Párosítás a rádióval"));
    pairBtn->setToolTip(tr("Azt a hangkártyát választja, amelyik ugyanazon az USB hubon van, mint a rádió CAT "
                           "portja (pl. a rádió beépített USB hangkártyája vagy egy közös interfészdoboz)."));
    connect(pairBtn, &QPushButton::clicked, this, [this] { pairAudio(false); });
    auf->addRow(QString(), pairBtn);
    pairLabel_ = new QLabel;
    pairLabel_->setWordWrap(true);
    auf->addRow(pairLabel_);
#ifdef Q_OS_WIN
    auto* note = new QLabel(tr("Az eszközöket a Windows hangrendszerének stabil azonosítója jelöli, így újraindítás "
                               "vagy USB újracsatlakoztatás után is ugyanazt találjuk meg (ugyanabba az USB aljzatba "
                               "dugva). Új eszköz bedugásakor a lista magától frissül."));
#else
    auto* note = new QLabel(tr("Az eszközöket a PipeWire stabil neve azonosítja, így újraindítás vagy USB "
                               "újracsatlakoztatás után is ugyanazt találjuk meg. Új eszköz bedugásakor a lista "
                               "magától frissül."));
#endif
    note->setWordWrap(true);
    auf->addRow(note);
    if (audio_ && !audio_->isConnected()) {
        auto* err = new QLabel(audio_->lastError());
        err->setStyleSheet("color: #e06060");
        err->setWordWrap(true);
        auf->addRow(err);
    }
    fillAudio();
    if (audio_)
        connect(audio_, &AudioEngine::devicesChanged, this, &SettingsDialog::fillAudio);
    tabs->addTab(scrollable(au), tr("Hang"));

    // Radio
    auto* rg = new QWidget;
    auto* rgf = new QFormLayout(rg);
    rigModel_ = makeCombo();
    rigModel_->setEditable(true);
    rigModel_->setInsertPolicy(QComboBox::NoInsert);
    rigModel_->addItem(tr("Nincs (csak hang)"), 0);
    for (const auto& m : RigControl::models())
        rigModel_->addItem(QString("%1  [%2]").arg(m.name).arg(m.id), m.id);
    rigModel_->completer()->setFilterMode(Qt::MatchContains);
    rigModel_->completer()->setCompletionMode(QCompleter::PopupCompletion);
    rigModel_->setCurrentIndex(std::max(0, rigModel_->findData(s.rig.model)));
    catOn_ = new QCheckBox(tr("CAT vezérlés (frekvencia, üzemmód, mérők)"));
    catOn_->setChecked(s.rig.catEnabled);
    catOn_->setToolTip(tr("Kikapcsolva a program nem küld CAT parancsot. A PTT ilyenkor a soros port RTS vagy DTR "
                          "vonalán megy (a program maga kapcsolja), vagy VOX-szal."));
    rgf->addRow(QString(), catOn_);
    rgf->addRow(tr("Rig típus (Hamlib):"), rigModel_);

    port_ = makeCombo();
    port_->setEditable(true);
    pttPort_ = makeCombo();
    pttPort_->setEditable(true);
    fillPorts();
    auto* refresh = new QPushButton(tr("Portok frissítése"));
    connect(refresh, &QPushButton::clicked, this, &SettingsDialog::fillPorts);
    rgf->addRow(tr("CAT port:"), port_);
    connect(port_, &QComboBox::currentIndexChanged, this, [this] { pairAudio(true); });
    rgf->addRow(QString(), refresh);
#ifdef Q_OS_WIN
    auto* pnote = new QLabel(tr("A COM port számát a Windows az eszközhöz rendeli, így újraindítás után is ugyanaz "
                                "marad (Eszközkezelő → Portok (COM és LPT)). rigctld használatához válaszd a "
                                "„Hamlib NET rigctl” típust és add meg: localhost:4532. A sebességnek egyeznie kell a rádió CAT "
                                "menüjében beállítottal (pl. FT-897: 019 CAT RATE); automatikus módban a program "
                                "végigpróbálja a lehetséges értékeket."));
#else
    auto* pnote = new QLabel(tr("A /dev/serial/by-id útvonal a rádió USB-azonosítóját tartalmazza, ezért nem "
                                "„vándorol” újraindításkor, mint a /dev/ttyUSB0. rigctld használatához válaszd a "
                                "„Hamlib NET rigctl” típust és add meg: localhost:4532. A sebességnek egyeznie kell a rádió CAT "
                                "menüjében beállítottal (pl. FT-897: 019 CAT RATE); automatikus módban a program "
                                "végigpróbálja a lehetséges értékeket."));
#endif
    pnote->setWordWrap(true);
    rgf->addRow(pnote);
    baud_ = makeCombo();
    baud_->addItem(tr("Automatikus felismerés"), 0);
    for (int b : {4800, 9600, 19200, 38400, 57600, 115200})
        baud_->addItem(QString::number(b), b);
    baud_->setCurrentIndex(std::max(0, baud_->findData(s.rig.baud)));
    rgf->addRow(tr("Sebesség (baud):"), baud_);
    ptt_ = makeCombo();
    ptt_->addItem(tr("CAT parancs"), "CAT");
    ptt_->addItem(tr("RTS vonal"), "RTS");
    ptt_->addItem(tr("DTR vonal"), "DTR");
    ptt_->addItem(tr("VOX (nincs PTT vezérlés)"), "VOX");
    ptt_->setCurrentIndex(std::max(0, ptt_->findData(s.rig.pttMethod)));
    rgf->addRow(tr("PTT módja:"), ptt_);
    rgf->addRow(tr("PTT port (ha eltér):"), pttPort_);
    catNote_ = new QLabel(tr("CAT nélkül a „CAT parancs” PTT nem működik: válaszd az RTS vagy DTR vonalat, vagy a VOX-ot."));
    catNote_->setWordWrap(true);
    rgf->addRow(catNote_);

    // Manual CAT settings: everything Hamlib would otherwise take from the rig model's defaults.
    auto* man = new QGroupBox(tr("Kézi CAT beállítások"));
    auto* mf = new QFormLayout(man);
    auto* mnote = new QLabel(tr("Az „Alapértelmezett” a kiválasztott rig típus gyári értékét használja. Csak akkor "
                                "módosítsd, ha a rádió CAT menüje mást ír, vagy a rig nem válaszol."));
    mnote->setWordWrap(true);
    mf->addRow(mnote);
    auto choice = [](std::initializer_list<std::pair<QString, QVariant>> items, const QVariant& cur) {
        auto* c = makeCombo();
        for (const auto& [text, value] : items)
            c->addItem(text, value);
        c->setCurrentIndex(std::max(0, c->findData(cur)));
        return c;
    };
    const QString def = tr("Alapértelmezett");
    dataBits_ = choice({{def, 0}, {"8", 8}, {"7", 7}}, s.rig.dataBits);
    mf->addRow(tr("Adatbitek:"), dataBits_);
    stopBits_ = choice({{def, 0}, {"1", 1}, {"2", 2}}, s.rig.stopBits);
    mf->addRow(tr("Stopbitek:"), stopBits_);
    parity_ = choice({{def, QString()}, {tr("Nincs"), "None"}, {tr("Páros"), "Even"}, {tr("Páratlan"), "Odd"}},
                     s.rig.parity);
    mf->addRow(tr("Paritás:"), parity_);
    handshake_ = choice({{def, QString()}, {tr("Nincs"), "None"}, {"XON/XOFF", "XONXOFF"},
                         {tr("Hardveres (RTS/CTS)"), "Hardware"}},
                        s.rig.handshake);
    mf->addRow(tr("Kézfogás:"), handshake_);
    dtr_ = choice({{def, QString()}, {tr("Magas"), "ON"}, {tr("Alacsony"), "OFF"}}, s.rig.dtrState);
    mf->addRow(tr("DTR vonal:"), dtr_);
    rts_ = choice({{def, QString()}, {tr("Magas"), "ON"}, {tr("Alacsony"), "OFF"}}, s.rig.rtsState);
    mf->addRow(tr("RTS vonal:"), rts_);
    auto* lineNote = new QLabel(tr("Egyes interfészek a DTR vagy RTS vonalról kapják a tápot, vagy ezzel adásba "
                                   "kapcsolnak: ha a rádió magától adásba megy, állítsd „Alacsony”-ra."));
    lineNote->setWordWrap(true);
    mf->addRow(lineNote);
    writeDelay_ = new QSpinBox;
    writeDelay_->setRange(0, 500);
    writeDelay_->setSuffix(" ms");
    writeDelay_->setSpecialValueText(def);
    writeDelay_->setValue(s.rig.writeDelayMs);
    mf->addRow(tr("Szünet parancsok után:"), writeDelay_);
    civ_ = new QLineEdit(s.rig.civAddress);
    civ_->setPlaceholderText(tr("pl. 94 (csak Icom)"));
    civ_->setValidator(new QRegularExpressionValidator(QRegularExpression("(0[xX])?[0-9A-Fa-f]{1,2}[hH]?"), civ_));
    mf->addRow(tr("CI-V cím (hex):"), civ_);
    pollMs_ = new QSpinBox;
    pollMs_->setRange(200, 10000);
    pollMs_->setSingleStep(100);
    pollMs_->setSuffix(" ms");
    pollMs_->setValue(s.rig.pollMs);
    mf->addRow(tr("Lekérdezés gyakorisága:"), pollMs_);
    modeCtl_ = choice({{tr("DATA-U (ha nincs, USB)"), "DATA"}, {QStringLiteral("USB"), "USB"},
                       {tr("Ne állítsa (kézzel állítom)"), "NONE"}},
                      s.rig.modeControl);
    mf->addRow(tr("Üzemmód beállítása:"), modeCtl_);
    auto* reset = new QPushButton(tr("Alapértékek visszaállítása"));
    connect(reset, &QPushButton::clicked, this, [this] {
        for (QComboBox* c : {dataBits_, stopBits_, parity_, handshake_, dtr_, rts_})
            c->setCurrentIndex(0);
        writeDelay_->setValue(0);
        civ_->clear();
        pollMs_->setValue(RigSettings{}.pollMs);
        modeCtl_->setCurrentIndex(0);
    });
    mf->addRow(QString(), reset);
    rgf->addRow(man);

    // Test the settings on the screen before saving them.
    if (rig_) {
        auto* test = new QGroupBox(tr("Próba"));
        auto* tl = new QVBoxLayout(test);
        auto* row = new QHBoxLayout;
        auto* testCat = new QPushButton(tr("CAT teszt"));
        testCat->setToolTip(tr("Megnyitja a rigot a fenti (még nem mentett) beállításokkal."));
        testPtt_ = new QPushButton(tr("PTT teszt"));
        testPtt_->setCheckable(true);
        testPtt_->setEnabled(false);
        testPtt_->setToolTip(tr("Adásba kapcsolja a rádiót hang nélkül, legfeljebb 5 másodpercre."));
        row->addWidget(testCat);
        row->addWidget(testPtt_);
        row->addStretch(1);
        tl->addLayout(row);
        testLabel_ = new QLabel;
        testLabel_->setWordWrap(true);
        tl->addWidget(testLabel_);
        rgf->addRow(test);
        pttOff_ = new QTimer(this);
        pttOff_->setSingleShot(true);
        pttOff_->setInterval(5000);
        connect(pttOff_, &QTimer::timeout, this, [this] { testPtt_->setChecked(false); });
        connect(testCat, &QPushButton::clicked, this, [this] {
            testPtt_->setChecked(false);
            rigTested_ = true;
            testLabel_->setText(tr("Csatlakozás…"));
            rig_->open(currentRig());
        });
        connect(rig_, &RigControl::statusChanged, this, [this](bool open, const QString& msg) {
            if (!rigTested_)
                return;
            QString text = msg;
            if (open && rig_->frequency() > 0)
                text += tr(" – %1 kHz").arg(QLocale().toString(rig_->frequency() / 1000.0, 'f', 3));
            testLabel_->setText(text);
            testPtt_->setEnabled(open);
            if (!open)
                testPtt_->setChecked(false);
        });
        connect(testPtt_, &QPushButton::toggled, this, [this](bool on) {
            rig_->setPtt(on);
            on ? pttOff_->start() : pttOff_->stop();
        });
        connect(rig_, &RigControl::pttChanged, this, [this](bool on) {
            if (!rigTested_)
                return;
            testLabel_->setText(on ? tr("PTT bekapcsolva – a rádiónak adásban kell lennie.") : tr("PTT kikapcsolva."));
            if (!on && testPtt_->isChecked()) {
                QSignalBlocker b(testPtt_);
                testPtt_->setChecked(false);
            }
        });
    }

    // Serial-only fields make no sense for rigctld (host:port); lines used for PTT or handshake are taken.
    // Without CAT only the PTT port and its other line ("keep on") matter.
    auto updateEnabled = [this] {
        const bool serial = isSerialPortName(port_->currentText().trimmed()) ||
                            isSerialPortName(port_->currentData().toString());
        const bool cat = catOn_->isChecked();
        const QString ptt = ptt_->currentData().toString();
        for (QWidget* w : std::initializer_list<QWidget*>{rigModel_, baud_, writeDelay_, civ_, pollMs_, modeCtl_})
            w->setEnabled(cat);
        for (QWidget* w : std::initializer_list<QWidget*>{dataBits_, stopBits_, parity_, handshake_})
            w->setEnabled(cat && serial);
        const bool linePtt = ptt == "RTS" || ptt == "DTR";
        const bool pttSerial = linePtt && (isSerialPortName(pttPort_->currentText().trimmed()) ||
                                           isSerialPortName(pttPort_->currentData().toString()));
        dtr_->setEnabled(cat ? serial || pttSerial : linePtt);
        rts_->setEnabled(cat ? serial || pttSerial : linePtt);
        const bool samePort = !cat || pttPort_->currentText().trimmed().isEmpty();
        if (samePort && ptt == "DTR")
            dtr_->setEnabled(false);
        if ((samePort && ptt == "RTS") || (cat && handshake_->currentData().toString() == "Hardware"))
            rts_->setEnabled(false);
        catNote_->setVisible(!cat && ptt == "CAT");
    };
    connect(catOn_, &QCheckBox::toggled, this, updateEnabled);
    connect(rigModel_, &QComboBox::currentIndexChanged, this, updateEnabled);
    connect(port_, &QComboBox::currentTextChanged, this, updateEnabled);
    connect(pttPort_, &QComboBox::currentTextChanged, this, updateEnabled);
    connect(ptt_, &QComboBox::currentIndexChanged, this, updateEnabled);
    connect(handshake_, &QComboBox::currentIndexChanged, this, updateEnabled);
    updateEnabled();
    tabs->addTab(scrollable(rg), tr("Rádió"));

    // Display + decoder
    auto* ui = new QWidget;
    auto* uif = new QFormLayout(ui);
    language_ = new QComboBox;
    language_->addItem(tr("Rendszer nyelve (%1)").arg(i18n::nativeName(i18n::resolve(QString()))), QString());
    for (const QString& code : i18n::languages())
        language_->addItem(i18n::nativeName(code), code);
    language_->setCurrentIndex(std::max(0, language_->findData(s.language)));
    uif->addRow(tr("Nyelv:"), language_);
    auto* langNote = new QLabel(tr("A nyelv a program újraindítása után vált."));
    langNote->setWordWrap(true);
    uif->addRow(QString(), langNote);
    fontPt_ = new QSpinBox;
    fontPt_->setRange(7, 28);
    fontPt_->setValue(s.decodeFontPt);
    fontPt_->setSuffix(" pt");
    uif->addRow(tr("Dekódlista betűmérete:"), fontPt_);
    fMin_ = new QSpinBox;
    fMax_ = new QSpinBox;
    for (auto* sb : {fMin_, fMax_}) {
        sb->setRange(0, 5000);
        sb->setSingleStep(100);
        sb->setSuffix(" Hz");
    }
    fMin_->setValue(static_cast<int>(s.decoderMinFreq));
    fMax_->setValue(static_cast<int>(s.decoderMaxFreq));
    uif->addRow(tr("Dekódolás alsó határa:"), fMin_);
    uif->addRow(tr("Dekódolás felső határa:"), fMax_);
    speak_ = new QCheckBox(tr("Fontos események bemondása képernyőolvasóval"));
    speak_->setChecked(s.speak);
    speakCq_ = new QCheckBox(tr("A CQ hívásokat is mondja be"));
    speakCq_->setChecked(s.speakCq);
    spokenList_ = new QCheckBox(tr("Képernyőolvasó mód (egyoszlopos dekódlista)"));
    spokenList_->setChecked(s.spokenList);
    uif->addRow(QString(), speak_);
    uif->addRow(QString(), speakCq_);
    if (!speech::canAnnounce()) {
        speak_->setEnabled(false);
        speakCq_->setEnabled(false);
        uif->addRow(QString(), new QLabel(tr("A bemondáshoz Qt 6.8 vagy újabb kell.")));
    }
    uif->addRow(QString(), spokenList_);
    checkUpdates_ = new QCheckBox(tr("Új verzió keresése naponta (GitHub, csak jelzés)"));
    checkUpdates_->setChecked(s.checkUpdates);
    uif->addRow(QString(), checkUpdates_);
    tabs->addTab(scrollable(ui), tr("Megjelenés"));

    // Network
    auto* nw = new QWidget;
    auto* nwf = new QFormLayout(nw);
    udpOn_ = new QCheckBox(tr("WSJT-X kompatibilis UDP üzenetek küldése"));
    udpOn_->setChecked(s.udpEnabled);
    udpHost_ = new QLineEdit(s.udpHost);
    udpPort_ = new QSpinBox;
    udpPort_->setRange(1, 65535);
    udpPort_->setValue(s.udpPort);
    nwf->addRow(udpOn_);
    nwf->addRow(tr("Cím:"), udpHost_);
    nwf->addRow(tr("Port:"), udpPort_);
    auto* nnote = new QLabel(tr("GridTracker2, naplóprogramok és más kiegészítők ugyanúgy kapcsolódnak, mint a "
                                "WSJT-X-hez (alapértelmezés: 127.0.0.1:2237)."));
    nnote->setWordWrap(true);
    nwf->addRow(nnote);
    pskOn_ = new QCheckBox(tr("Vett állomások feltöltése a PSK Reporterre"));
    pskOn_->setChecked(s.pskEnabled);
    pskAntenna_ = new QLineEdit(s.pskAntenna);
    pskAntenna_->setPlaceholderText(tr("pl. EFHW 40 m, 10 m magasan"));
    nwf->addRow(pskOn_);
    nwf->addRow(tr("Antenna (nem kötelező):"), pskAntenna_);
    auto* pskNote = new QLabel(tr("A pskreporter.info térképén így mások is látják, kiket hallasz, és te is "
                                "látod, ki hall téged. Kb. 5 percenként egy csomag megy ki; hívójel és lokátor "
                                "kell hozzá. AP-vel dekódolt sorokat nem tölt fel."));
    pskNote->setWordWrap(true);
    nwf->addRow(pskNote);
    ntpOn_ = new QCheckBox(tr("Óra ellenőrzése NTP-szerverrel"));
    ntpOn_->setChecked(s.ntpCheck);
    ntpServer_ = new QLineEdit(s.ntpServer);
    ntpServer_->setPlaceholderText("pool.ntp.org");
    connect(ntpOn_, &QCheckBox::toggled, ntpServer_, &QWidget::setEnabled);
    ntpServer_->setEnabled(s.ntpCheck);
    nwf->addRow(ntpOn_);
    nwf->addRow(tr("NTP-szerver:"), ntpServer_);
    auto* ntpNote = new QLabel(tr("Induláskor és 10 percenként megméri, mennyit tér el a gép órája. Az FT8-hoz "
                                "±0,1 s pontosság kell. A rendszer saját időszinkronját nem állítja."));
    ntpNote->setWordWrap(true);
    nwf->addRow(ntpNote);
    webPassword_ = new QLineEdit;
    webPassword_->setEchoMode(QLineEdit::Password);
    webPassword_->setPlaceholderText(s.webPasswordHash.isEmpty() ? tr("még nincs beállítva")
                                                                 : tr("üresen hagyva nem változik"));
    webPort_ = new QSpinBox;
    webPort_->setRange(1, 65535);
    webPort_->setValue(s.webPort);
    nwf->addRow(tr("Webes jelszó:"), webPassword_);
    nwf->addRow(tr("Webes port:"), webPort_);
    auto* webNote = new QLabel(tr("Böngészős vezérlés ablak nélküli gépen: „ft8next --headless”. Csak a helyi "
                                  "hálózatról (és Tailscale-ről) érhető el; a változás a következő indításkor él."));
    webNote->setWordWrap(true);
    nwf->addRow(webNote);
    tabs->addTab(scrollable(nw), tr("Hálózat"));

    // Alerts
    auto* al = new QWidget;
    auto* alv = new QVBoxLayout(al);
    auto* alHelp = new QLabel(tr("A dekód-listában színnel és az „Ország” oszlopban jelzi, ha egy állomással még "
                                 "nem volt QSO-d a naplóid szerint."));
    alHelp->setWordWrap(true);
    alv->addWidget(alHelp);
    auto mk = [&](const QString& t, bool on) {
        auto* c = new QCheckBox(t);
        c->setChecked(on);
        alv->addWidget(c);
        return c;
    };
    alDxcc_ = mk(tr("Új DXCC ország (még sosem)"), s.alertNewDxcc);
    alDxccBand_ = mk(tr("Új DXCC ország ezen a sávon"), s.alertNewDxccBand);
    alGrid_ = mk(tr("Új lokátor (4 karakteres négyzet)"), s.alertNewGrid);
    alGridBand_ = mk(tr("Új lokátor ezen a sávon"), s.alertNewGridBand);
    alCall_ = mk(tr("Új hívójel"), s.alertNewCall);
    alCallBand_ = mk(tr("Új hívójel ezen a sávon"), s.alertNewCallBand);
    alNotify_ = mk(tr("Asztali értesítés, ha új DXCC ország hív CQ-t"), s.alertNotify);
    lotwMark_ = mk(tr("LoTW-felhasználók jelölése (✓, heti listaletöltés az ARRL-től)"), s.lotwMark);
    alv->addSpacing(8);
    alv->addWidget(new QLabel(tr("További naplók (ADIF), amelyek QSO-it is figyelembe veszi:")));
    logs_ = new QListWidget;
    logs_->addItems(s.extraLogs);
    logs_->setMinimumHeight(80);
    alv->addWidget(logs_);
    auto* lb = new QHBoxLayout;
    auto* addLog = new QPushButton(tr("Hozzáadás…"));
    auto* rmLog = new QPushButton(tr("Eltávolítás"));
    connect(addLog, &QPushButton::clicked, this, [this] {
        const QStringList files = QFileDialog::getOpenFileNames(this, tr("ADIF napló"), QDir::homePath(),
                                                                tr("ADIF (*.adi *.adif *.ADI);;Minden fájl (*)"));
        for (const QString& f : files)
            if (logs_->findItems(f, Qt::MatchExactly).isEmpty())
                logs_->addItem(f);
    });
    connect(rmLog, &QPushButton::clicked, this, [this] { delete logs_->currentItem(); });
    lb->addWidget(addLog);
    lb->addWidget(rmLog);
    lb->addStretch();
    alv->addLayout(lb);
    auto* logNote = new QLabel(tr("A WSJT-X és JTDX naplóját magától felveszi, ha megtalálja. A saját naplód "
                                  "mindig számít."));
    logNote->setWordWrap(true);
    alv->addWidget(logNote);
    alv->addStretch();
    tabs->addTab(scrollable(al), tr("Riasztások"));

    // Log upload
    auto* up = new QWidget;
    auto* upf = new QFormLayout(up);
    lotwOn_ = new QCheckBox(tr("QSO-k feltöltése a LoTW-re (ARRL Logbook of the World)"));
    lotwOn_->setChecked(s.qsl.lotwEnabled);
    upf->addRow(lotwOn_);
    lotwLoc_ = makeCombo();
    lotwLoc_->setEditable(true);
    lotwLoc_->addItems(QslUploader::tqslLocations());
    lotwLoc_->setCurrentText(s.qsl.lotwLocation);
    upf->addRow(tr("TQSL állomáshely:"), lotwLoc_);
    tqslPath_ = new QLineEdit(s.qsl.tqslPath);
    upf->addRow(tr("TQSL program:"), tqslPath_);
#ifdef Q_OS_WIN
    auto* lotwNote = new QLabel(tr("A feltöltést a TQSL program végzi (arrl.org/tqsl-download), a te "
                                   "tanúsítványoddal. Az állomáshelyet a TQSL-ben kell egyszer létrehozni; "
                                   "minden naplózott QSO után magától aláírja és feltölti."));
#else
    auto* lotwNote = new QLabel(tr("A feltöltést a TQSL program végzi (sudo apt install trustedqsl), a te "
                                   "tanúsítványoddal. Az állomáshelyet a TQSL-ben kell egyszer létrehozni; "
                                   "minden naplózott QSO után magától aláírja és feltölti."));
#endif
    lotwNote->setWordWrap(true);
    upf->addRow(lotwNote);
    qrzOn_ = new QCheckBox(tr("QSO-k feltöltése a QRZ.com naplóba"));
    qrzOn_->setChecked(s.qsl.qrzEnabled);
    upf->addRow(qrzOn_);
    qrzKey_ = new QLineEdit(s.qsl.qrzKey);
    qrzKey_->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    qrzKey_->setPlaceholderText(tr("XXXX-XXXX-XXXX-XXXX"));
    upf->addRow(tr("QRZ napló API kulcs:"), qrzKey_);
    auto* qrzNote = new QLabel(tr("A kulcsot a qrz.com naplód beállításainál találod (Settings → API). "
                                  "A QRZ a feltöltéshez előfizetést kérhet."));
    qrzNote->setWordWrap(true);
    upf->addRow(qrzNote);
    wavelogOn_ = new QCheckBox(tr("QSO-k feltöltése Wavelogba"));
    wavelogOn_->setChecked(s.qsl.wavelogEnabled);
    upf->addRow(wavelogOn_);
    wavelogUrl_ = new QLineEdit(s.qsl.wavelogUrl);
    wavelogUrl_->setPlaceholderText("https://log.example.com");
    upf->addRow(tr("Wavelog címe:"), wavelogUrl_);
    wavelogKey_ = new QLineEdit(s.qsl.wavelogKey);
    wavelogKey_->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    upf->addRow(tr("Wavelog API-kulcs:"), wavelogKey_);
    wavelogStation_ = makeCombo();
    if (!s.qsl.wavelogStation.isEmpty())
        wavelogStation_->addItem(s.qsl.wavelogStationName, s.qsl.wavelogStation);
    auto* wlFetch = new QPushButton(tr("Lekérdezés"));
    auto* wlRow = new QHBoxLayout;
    wlRow->addWidget(wavelogStation_, 1);
    wlRow->addWidget(wlFetch);
    upf->addRow(tr("Wavelog állomás:"), wlRow);
    auto* wlStatus = new QLabel;
    wlStatus->setWordWrap(true);
    upf->addRow(wlStatus);
    connect(wlFetch, &QPushButton::clicked, this, [this, wlFetch, wlStatus] {
        wlFetch->setEnabled(false);
        wlStatus->setText("…");
        QslUploader::fetchStations(this, wavelogUrl_->text(), wavelogKey_->text().trimmed(),
                                   [this, wlFetch, wlStatus](const QList<QslUploader::Station>& list, const QString& error) {
            wlFetch->setEnabled(true);
            wlStatus->setText(error);
            if (list.isEmpty())
                return;
            const QString chosen = wavelogStation_->currentData().toString();
            wavelogStation_->clear();
            for (const auto& st : list)
                wavelogStation_->addItem(st.name, st.id);
            // Never pick one of several behind the user's back.
            const int at = wavelogStation_->findData(chosen);
            wavelogStation_->setCurrentIndex(at >= 0 ? at : list.size() == 1 ? 0 : -1);
            if (wavelogStation_->currentIndex() < 0)
                wlStatus->setText(tr("Válaszd ki az állomást a listából."));
        });
    });
    auto* wlNote = new QLabel(tr("A Wavelogban írási jogú API-kulcsot hozz létre, írd be a címmel együtt, majd "
                                 "kérdezd le az állomást. Az állomás hívójele és lokátora egyezzen azzal, amivel "
                                 "forgalmazol."));
    wlNote->setWordWrap(true);
    upf->addRow(wlNote);
    auto* wlPlain = new QLabel(tr("Figyelem: http:// címnél a kulcs titkosítatlanul megy át a hálózaton."));
    wlPlain->setWordWrap(true);
    upf->addRow(wlPlain);
    auto showPlain = [wlPlain](const QString& url) {
        wlPlain->setVisible(url.trimmed().startsWith("http://", Qt::CaseInsensitive));
    };
    connect(wavelogUrl_, &QLineEdit::textChanged, wlPlain, showPlain);
    showPlain(wavelogUrl_->text());
    auto* upNote = new QLabel(tr("Ha épp nincs net vagy a szerver nem válaszol, a QSO-k várakoznak, és a "
                                 "program 10 percenként újra próbálja."));
    upNote->setWordWrap(true);
    upf->addRow(upNote);
    tabs->addTab(scrollable(up), tr("Feltöltés"));

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto* lay = new QVBoxLayout(this);
    lay->addWidget(tabs);
    lay->addWidget(buttons);   // always visible, outside the scroll areas
    resize(620, 460);
}

QWidget* SettingsDialog::scrollable(QWidget* page)
{
    auto* sa = new QScrollArea;
    sa->setWidget(page);
    sa->setWidgetResizable(true);
    sa->setFrameShape(QFrame::NoFrame);
    sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);   // wrap text instead of scrolling sideways
    // Long entries (by-id port names, rig models) must not force the page wider than the dialog.
    return sa;
}

void SettingsDialog::fillAudio()
{
    const QString in = audioIn_->count() ? audioIn_->currentData().toString() : s_.audioIn;
    const QString out = audioOut_->count() ? audioOut_->currentData().toString() : s_.audioOut;
    audioIn_->clear();
    audioOut_->clear();
    audioIn_->addItem(tr("Rendszer alapértelmezett"), QString());
    audioOut_->addItem(tr("Rendszer alapértelmezett"), QString());
    if (audio_)
        for (const auto& d : audio_->devices())
            (d.isSource ? audioIn_ : audioOut_)->addItem(d.description, d.name);
    auto select = [](QComboBox* c, const QString& name) {
        int i = c->findData(name);
        if (i < 0 && !name.isEmpty()) {   // remembered device is unplugged right now
            c->addItem(QObject::tr("%1 (nincs csatlakoztatva)").arg(name), name);
            i = c->count() - 1;
        }
        c->setCurrentIndex(std::max(0, i));
    };
    select(audioIn_, in);
    select(audioOut_, out);
}

QString SettingsDialog::currentCatPort() const
{
    const QString data = port_->currentData().toString();
    return data.isEmpty() || port_->currentText() != port_->itemText(port_->currentIndex()) ? port_->currentText().trimmed()
                                                                                           : data;
}

void SettingsDialog::pairAudio(bool onlyIfDefault)
{
    if (!audio_ || !pairLabel_)
        return;
    const auto rig = usbLocationOfSerialPort(currentCatPort());
    if (!rig.valid()) {
        if (!onlyIfDefault)
            pairLabel_->setText(tr("A CAT port nem USB-eszköz (vagy nincs kiválasztva), így nincs mihez párosítani."));
        return;
    }
    // Best source and sink by shared hub depth (at least one hub in common).
    QString inName, outName, inDesc, outDesc;
    int inDepth = 0, outDepth = 0;
    for (const auto& d : audio_->devices()) {
        const auto loc = usbLocationOfAudioDevice(d);
        if (!loc.valid())
            continue;
        const int depth = ft8::sharedHubDepth(rig, loc);
        if (d.isSource && depth > inDepth) {
            inDepth = depth;
            inName = d.name;
            inDesc = d.description;
        } else if (!d.isSource && depth > outDepth) {
            outDepth = depth;
            outName = d.name;
            outDesc = d.description;
        }
    }
    if (inName.isEmpty() && outName.isEmpty()) {
        if (!onlyIfDefault)
            pairLabel_->setText(tr("Nem találtam hangkártyát a rádió USB hubján. Ha külön hangkártyát használsz "
                                   "(pl. a rádió DATA aljzatához), válaszd ki kézzel."));
        return;
    }
    auto apply = [&](QComboBox* c, const QString& name) {
        if (name.isEmpty() || (onlyIfDefault && c->currentIndex() > 0))
            return false;
        const int i = c->findData(name);
        if (i < 0)
            return false;
        c->setCurrentIndex(i);
        return true;
    };
    const bool a = apply(audioIn_, inName);
    const bool b = apply(audioOut_, outName);
    if (a || b || !onlyIfDefault)
        pairLabel_->setText(tr("A rádió USB hubján: bemenet „%1”, kimenet „%2”.%3")
                                .arg(inDesc.isEmpty() ? tr("nincs") : inDesc, outDesc.isEmpty() ? tr("nincs") : outDesc,
                                     (a || b) ? tr(" Kiválasztva.") : QString()));
}

void SettingsDialog::fillPorts()
{
    const QString cur = port_->count() ? port_->currentText() : s_.rig.port;
    const QString curPtt = pttPort_->count() ? pttPort_->currentText() : s_.rig.pttPort;
    port_->clear();
    pttPort_->clear();
    pttPort_->addItem(QString());
    for (const auto& p : RigControl::serialPorts()) {
        port_->addItem(p.label, p.stablePath);
        pttPort_->addItem(p.label, p.stablePath);
    }
    auto select = [](QComboBox* c, const QString& v) {
        int i = c->findData(v);
        if (i < 0)
            i = c->findText(v);
        if (i < 0 && !v.isEmpty()) {
            c->addItem(v, v);
            i = c->count() - 1;
        }
        c->setCurrentIndex(std::max(0, i));
    };
    select(port_, cur);
    select(pttPort_, curPtt);
}

SettingsDialog::~SettingsDialog()
{
    if (rig_ && testPtt_ && testPtt_->isChecked())
        rig_->setPtt(false);
}

RigSettings SettingsDialog::currentRig() const
{
    RigSettings r;
    r.model = rigModel_->currentData().toInt();
    r.catEnabled = catOn_->isChecked();
    auto portValue = [](QComboBox* c) {
        const QString data = c->currentData().toString();
        return data.isEmpty() || c->currentText() != c->itemText(c->currentIndex()) ? c->currentText().trimmed() : data;
    };
    r.port = portValue(port_);
    r.pttPort = portValue(pttPort_);
    r.baud = baud_->currentData().toInt();
    r.pttMethod = ptt_->currentData().toString();
    r.dataBits = dataBits_->currentData().toInt();
    r.stopBits = stopBits_->currentData().toInt();
    r.parity = parity_->currentData().toString();
    r.handshake = handshake_->currentData().toString();
    r.dtrState = dtr_->isEnabled() ? dtr_->currentData().toString() : QString();
    r.rtsState = rts_->isEnabled() ? rts_->currentData().toString() : QString();
    r.writeDelayMs = writeDelay_->value();
    r.civAddress = civ_->text().trimmed();
    r.pollMs = pollMs_->value();
    r.modeControl = modeCtl_->currentData().toString();
    return r;
}

void SettingsDialog::accept()
{
    const auto n = webPassword_->text().size();
    if (n > 0 && n < webauth::kMinPassword) {
        QMessageBox::warning(this, windowTitle(),
                             tr("A webes jelszó legalább %1 karakter legyen.").arg(webauth::kMinPassword));
        return;
    }
    QDialog::accept();
}

AppSettings SettingsDialog::result() const
{
    AppSettings r = s_;
    r.myCall = call_->text().trimmed().toUpper();
    QString g = grid_->text().trimmed();
    if (g.size() >= 4)
        g = g.left(2).toUpper() + g.mid(2, 2) + g.mid(4).toLower();
    r.myGrid = g;
    r.maxRetries = retries_->value();
    r.contest = contest_->currentIndex();
    r.webPort = webPort_->value();
    if (webPassword_->text().size() >= webauth::kMinPassword)
        r.webPasswordHash = webauth::hashPassword(webPassword_->text());
    r.fdClass = fdClass_->text().trimmed().toUpper();
    r.fdSection = fdSection_->text().trimmed().toUpper();
    r.ruState = ruState_->text().trimmed().toUpper();
    r.ruSerial = ruSerial_->value();
    r.vhfSerial = vhfSerial_->value();
    r.apDecoding = ap_->isChecked();
    r.audioIn = audioIn_->currentData().toString();
    r.audioOut = audioOut_->currentData().toString();
    r.rig = currentRig();
    r.language = language_->currentData().toString();
    r.decodeFontPt = fontPt_->value();
    r.decoderMinFreq = fMin_->value();
    r.decoderMaxFreq = std::max(fMin_->value() + 200, fMax_->value());
    r.udpEnabled = udpOn_->isChecked();
    r.pskEnabled = pskOn_->isChecked();
    r.pskAntenna = pskAntenna_->text().trimmed();
    r.ntpCheck = ntpOn_->isChecked();
    r.ntpServer = ntpServer_->text().trimmed().isEmpty() ? QString("pool.ntp.org") : ntpServer_->text().trimmed();
    r.udpHost = udpHost_->text().trimmed();
    r.udpPort = udpPort_->value();
    r.alertNewDxcc = alDxcc_->isChecked();
    r.alertNewDxccBand = alDxccBand_->isChecked();
    r.alertNewGrid = alGrid_->isChecked();
    r.alertNewGridBand = alGridBand_->isChecked();
    r.alertNewCall = alCall_->isChecked();
    r.alertNewCallBand = alCallBand_->isChecked();
    r.alertNotify = alNotify_->isChecked();
    r.lotwMark = lotwMark_->isChecked();
    r.checkUpdates = checkUpdates_->isChecked();
    r.speak = speak_->isChecked();
    r.speakCq = speakCq_->isChecked();
    r.spokenList = spokenList_->isChecked();
    r.qsl.lotwEnabled = lotwOn_->isChecked();
    r.qsl.lotwLocation = lotwLoc_->currentText().trimmed();
    r.qsl.tqslPath = tqslPath_->text().trimmed().isEmpty() ? QString("tqsl") : tqslPath_->text().trimmed();
    r.qsl.qrzEnabled = qrzOn_->isChecked();
    r.qsl.qrzKey = qrzKey_->text().trimmed();
    r.qsl.wavelogEnabled = wavelogOn_->isChecked();
    r.qsl.wavelogUrl = wavelogUrl_->text().trimmed();
    r.qsl.wavelogKey = wavelogKey_->text().trimmed();
    r.qsl.wavelogStation = wavelogStation_->currentData().toString();
    r.qsl.wavelogStationName = wavelogStation_->currentText();
    r.extraLogs.clear();
    for (int i = 0; i < logs_->count(); ++i)
        r.extraLogs << logs_->item(i)->text();
    return r;
}
