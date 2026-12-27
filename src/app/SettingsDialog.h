// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "AppSettings.h"
#include <QDialog>

class QComboBox;
class QLineEdit;
class QSpinBox;
class QCheckBox;
class AudioEngine;
class RigControl;
class QPushButton;
class QLabel;
class QTimer;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    // rig (optional) is used by the CAT and PTT test buttons; it is reopened with the
    // settings on the screen, so the caller should reopen it if the dialog is cancelled.
    SettingsDialog(const AppSettings& s, AudioEngine* audio, RigControl* rig = nullptr, QWidget* parent = nullptr);
    ~SettingsDialog() override;
    AppSettings result() const;
    bool rigTested() const { return rigTested_; }

private:
    void fillAudio();
    void fillPorts();
    RigSettings currentRig() const;
    QString currentCatPort() const;
    // Select the sound card that shares a USB hub with the CAT port. With
    // onlyIfDefault, devices the user already chose are left alone.
    void pairAudio(bool onlyIfDefault);
    QWidget* scrollable(QWidget* page);

    AppSettings s_;
    AudioEngine* audio_;
    RigControl* rig_ = nullptr;
    bool rigTested_ = false;
    QComboBox *dataBits_, *stopBits_, *parity_, *handshake_, *dtr_, *rts_, *modeCtl_;
    QSpinBox *writeDelay_, *pollMs_;
    QLineEdit* civ_ = nullptr;
    QCheckBox* catOn_ = nullptr;
    QLabel* catNote_ = nullptr;
    QPushButton* testPtt_ = nullptr;
    QLabel* testLabel_ = nullptr;
    QTimer* pttOff_ = nullptr;
    QLineEdit *call_, *grid_, *udpHost_;
    QComboBox *audioIn_, *audioOut_, *rigModel_, *port_, *ptt_, *pttPort_, *baud_;
    QComboBox* contest_ = nullptr;
    QLineEdit* fdClass_ = nullptr;
    QLineEdit* fdSection_ = nullptr;
    QLineEdit* ruState_ = nullptr;
    QSpinBox* ruSerial_ = nullptr;
    QSpinBox* vhfSerial_ = nullptr;
    QSpinBox* webPort_ = nullptr;
    QLineEdit* webPassword_ = nullptr;
    void accept() override;
    QSpinBox *fontPt_, *udpPort_, *retries_, *fMin_, *fMax_;
    QCheckBox *udpOn_, *ap_, *pskOn_;
    QComboBox* language_ = nullptr;
    QLineEdit* pskAntenna_ = nullptr;
    QCheckBox* ntpOn_ = nullptr;
    QLineEdit* ntpServer_ = nullptr;
    QLabel* pairLabel_ = nullptr;
    QCheckBox *alDxcc_, *alDxccBand_, *alGrid_, *alGridBand_, *alCall_, *alCallBand_, *alNotify_;
    QCheckBox* lotwMark_ = nullptr;
    QCheckBox* checkUpdates_ = nullptr;
    QCheckBox *speak_ = nullptr, *speakCq_ = nullptr, *spokenList_ = nullptr;
    class QListWidget* logs_ = nullptr;
    QCheckBox *lotwOn_, *qrzOn_;
    QComboBox* lotwLoc_;
    QLineEdit *tqslPath_, *qrzKey_;
    QCheckBox* wavelogOn_ = nullptr;
    QLineEdit* wavelogUrl_ = nullptr;
    QLineEdit* wavelogKey_ = nullptr;
    QComboBox* wavelogStation_ = nullptr;   // item data: station id
};
