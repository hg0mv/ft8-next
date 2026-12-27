// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "AdifLogger.h"
#include "AppSettings.h"
#include "DecodeTableModel.h"
#include "Speech.h"
#include "rig/RigControl.h"
#include "core/ft4.hpp"
#include "core/cty.hpp"
#include "core/worked.hpp"
#include "core/ft4decoder.hpp"
#include "core/decoder.hpp"
#include "core/message.hpp"
#include "core/qso.hpp"

#include <set>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>

#include <atomic>
#include <memory>

class QComboBox;
class QLabel;
class NixieDisplay;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSlider;
class QSpinBox;
class QCheckBox;
class QTableView;
class QRadioButton;
class WaterfallWidget;
class AudioEngine;
class RigControl;
class WsjtxUdp;
class TimeSync;
struct fftwf_plan_s;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    // headless: never shown; what would be a message box goes to the terminal.
    explicit MainWindow(bool headless = false, QWidget* parent = nullptr);
    ~MainWindow() override;

    // Decode a WAV file as if it were a received slot (testing / offline use).
    void decodeFile(const QString& path);
    // Transmitter off and settings saved: the last thing before quitting.
    void shutdown();
    // Web control: what the page shows, and what it may do. webCommand returns
    // why it did nothing, or an empty string.
    QJsonObject webState() const;
    QString webCommand(const QString& name, const QJsonObject& args);
    bool txEnabled() const { return txEnabled_; }
    bool transmitting() const { return transmitting_; }

signals:
    // Headless: the newest spectrum for the web page, 600 bytes over 100-3100 Hz.
    void spectrumLine(const QByteArray& bins);

public:

protected:
    void closeEvent(QCloseEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;

private:
    void buildUi();
    void notice(const QString& title, const QString& text);
    // To the screen reader; status() also shows the text in the status bar.
    void say(const QString& text, bool urgent = false);
    void status(const QString& text, int ms);
    speech::Repeats repeats_;
    speech::AlertMemory alertsSaid_;
    speech::Edge outputRisk_;
    // F8 / F9: said aloud, and left in a field a screen reader can read.
    void readOut(const QString& text);
    void readStatus();
    QString speechOutputWarning() const;   // empty: speech cannot go on the air
    void toggleScreenReaderMode();
    bool readerInUse() const;
    void checkSpeechOutput();   // warn when the output becomes risky
    QLineEdit* statusRead_ = nullptr;
    QPointer<QWidget> focusBeforeStatus_;
    QTimer statusHide_;
    RigMeters meters_;
    const bool headless_;
    void applySettings(bool reopenDevices);
    void applyTheme();
    void setupColumns(QTableView* v);
    void tick();
    void updateWaterfall();
    bool webLine_ = false;
    float webFloor_ = 0;
    void startDecode(qint64 slotStartMs);
    void handleDecodes(qint64 slotStartMs, const std::vector<ft8::Decode>& decodes, bool live);
    void maybeStartTx(qint64 slotStartMs, double secInSlot);
    void startTransmission(const QString& message, double delaySec);
    void stopTransmission(bool completed);
    void logQso();
    void refreshRecentLog();
    QJsonArray recentLog_;   // the last QSOs, for the web page
    void refreshQsoPanel();
    void sendUdpStatus();
    void pickDecode(const DecodeRow& row);
    void setDialFrequency(double hz, bool commandRig);
    void openSettings();
    void fillRadioMenu(class QMenu* menu);
    void useProfile();   // reopen rig and audio after the active profile changed
    void openWav();
    void saveLastSlot();
    void toggleTune(bool on);
    void openTxLevelWizard();
    void setHound(bool on);
    void applyContest();
    std::string ownExchange() const;   // from the settings, for the current contest
    void warnExchange();
    void refreshDupes();
    std::set<std::string> dupes_;   // "CALL|band" already worked in the running contest
    std::string appliedExchange_;
    void updateHoundAvailable();
    void setTxEnabled(bool on);
    void rowActivated(const QModelIndex& index, bool qsoView);
    // FT8 (15 s periods) or FT4 (7.5 s periods).
    bool isFt4() const { return settings_.mode == "FT4"; }
    qint64 periodMs() const { return isFt4() ? 7500 : 15000; }
    double decodeAtSec() const;
    int slotParity(qint64 slotStartMs) const { return static_cast<int>((slotStartMs / periodMs()) % 2); }
    std::vector<ft8::Decode> runDecoder(const float* samples, int count);
    void setMode(const QString& mode, bool retune);
    void fillBandCombo();
    // Alerts: country file, worked-before index, desktop notifications.
    void loadCountryFile();
    void rebuildWorked();
    ft8::AlertOptions alertOptions() const;
    int alertFor(const std::string& call, const std::string& grid) const;
    void notifyAlert(const QString& call, const QString& country, int alert);
    QString countryOf(const std::string& call) const;

    AppSettings settings_;
    ft8::CallsignHashTable hashes_;
    std::unique_ptr<ft8::Decoder> decoder_;
    std::unique_ptr<ft8::Ft4Decoder> ft4Decoder_;
    std::atomic<bool> decoding_{false};
    ft8::QsoSequencer seq_;
    AdifLogger logger_;
    ft8::CtyDatabase cty_;
    ft8::WorkedIndex worked_;
    QHash<QString, qint64> notified_;   // call -> last desktop notification (ms)

    AudioEngine* audio_ = nullptr;
    RigControl* rig_ = nullptr;
    WsjtxUdp* udp_ = nullptr;
    class PskReporter* psk_ = nullptr;
    class QslUploader* qsl_ = nullptr;
    QLabel* qslLabel_ = nullptr;
    QLabel* pskLabel_ = nullptr;
    // Map: what we know about each station heard.
    struct HeardStation {
        QString grid;
        DecodeRow row;   // last message from it
    };
    QHash<QString, HeardStation> stations_;
    QString lastBand_;   // the band the map's stations were heard on
    void clearMap();
    class MapWindow* mapWin_ = nullptr;
    void openMap();
    void openMapWindow(bool show);
    class LogWindow* logWin_ = nullptr;
    void openLog();
    void openTimeSync();
    void updateClockState();
    class BandWatch* bandWatch_ = nullptr;
    class BandWatchWindow* bandWin_ = nullptr;
    class LotwUserList* lotw_ = nullptr;
    void setUpUpdateCheck();
    class QMessageBox* updateBox(const QString& text);
    class UpdateCheck* updates_ = nullptr;
    class QPushButton* updateButton_ = nullptr;
    QString updateSaid_;   // the version already announced in this run
    void openBandWatch();
    void updateBandLamps();
    void updateMap();
    TimeSync* timeSync_ = nullptr;
    class TimeSyncWindow* timeSyncWin_ = nullptr;
    int lastClockLevel_ = 0;

    DecodeTableModel* model_ = nullptr;
    QsoFilterModel* bandProxy_ = nullptr;
    QsoFilterModel* qsoProxy_ = nullptr;

    // UI
    WaterfallWidget* waterfall_ = nullptr;
    QTableView* bandView_ = nullptr;
    QTableView* qsoView_ = nullptr;
    QLineEdit* filterEdit_ = nullptr;
    QComboBox* bandCombo_ = nullptr;
    QPushButton* modeFt8_ = nullptr;
    QPushButton* modeFt4_ = nullptr;
    class LogoMark* logo_ = nullptr;
    class StatusIcon* lampCat_ = nullptr;
    class StatusIcon* lampAudio_ = nullptr;
    class StatusIcon* lampClock_ = nullptr;
    class StatusIcon* lampTx_ = nullptr;
    class SegmentMeter* inMeter_ = nullptr;
    class StepLeds* stepLeds_ = nullptr;
    QLabel* inLevelLabel_ = nullptr;
    QLabel* lcdSub_ = nullptr;
    QLabel* periodLabel_ = nullptr;
    QLabel* periodSecs_ = nullptr;
    NixieDisplay* freqLabel_ = nullptr;
    QLabel* rigLabel_ = nullptr;
    NixieDisplay* clockLabel_ = nullptr;
    QLabel* dtLabel_ = nullptr;
    QProgressBar* slotBar_ = nullptr;
    QLineEdit* dxCallEdit_ = nullptr;
    QLabel* dxInfo_ = nullptr;
    QLabel* nextMsgLabel_ = nullptr;
    QLabel* stepLabel_ = nullptr;
    QPushButton* txEnableBtn_ = nullptr;
    QPushButton* haltBtn_ = nullptr;
    QPushButton* cqBtn_ = nullptr;
    QPushButton* tuneBtn_ = nullptr;
    QSpinBox* rxSpin_ = nullptr;
    QSpinBox* txSpin_ = nullptr;
    QCheckBox* holdTx_ = nullptr;
    QCheckBox* houndCheck_ = nullptr;   // never saved: off at every start
    int houndFoxFreq_ = 0;              // where the Fox last addressed us
    int houndCallFreq_ = 0;             // where we call him
    QSlider* txLevel_ = nullptr;
    QLabel* txLevelLabel_ = nullptr;
    QRadioButton* txEven_ = nullptr;
    QRadioButton* txOdd_ = nullptr;
    QLineEdit* freeText_ = nullptr;

    QTimer timer_;
    QString currentMode_;          // mode the UI is set up for
    qint64 txDeadlineMs_ = 0;      // a transmission still running then is cut off
    qint64 txEndMs_ = 0;           // when PTT was last released
    qint64 lastSlot_ = -1;
    qint64 decodedSlot_ = -1;
    qint64 txSlot_ = -1;          // slot index of the current/last transmission
    bool txEnabled_ = false;
    bool transmitting_ = false;
    bool tuning_ = false;
    QString pendingFreeText_;
    QString currentTxMessage_;
    QDateTime qsoStart_;
    qint64 lastWaterfallMs_ = 0;
    int heartbeatCounter_ = 0;
    // Stations heard recently (for choosing a clear TX frequency).
    struct Heard {
        qint64 slotMs;
        int freq;
        QString text;
    };
    QVector<Heard> heard_;
    QPushButton* clearTxBtn_ = nullptr;
    void pickClearTxFrequency();
    void checkTxCollision();
    std::shared_ptr<std::vector<float>> lastSlotAudio_;
    qint64 lastSlotStartMs_ = 0;
    QString audioFormatInfo_;

    // waterfall FFT
    float* wfIn_ = nullptr;
    void* wfOut_ = nullptr;
    fftwf_plan_s* wfPlan_ = nullptr;
};
