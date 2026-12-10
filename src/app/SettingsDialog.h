// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "AppSettings.h"
#include <QDialog>

class QComboBox;
class QLineEdit;
class QSpinBox;
class QCheckBox;
class PipeWireAudio;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    SettingsDialog(const AppSettings& s, PipeWireAudio* audio, QWidget* parent = nullptr);
    AppSettings result() const;

private:
    void fillAudio();
    void fillPorts();
    QString currentCatPort() const;
    // Select the sound card that shares a USB hub with the CAT port. With
    // onlyIfDefault, devices the user already chose are left alone.
    void pairAudio(bool onlyIfDefault);
    QWidget* scrollable(QWidget* page);

    AppSettings s_;
    PipeWireAudio* audio_;
    QLineEdit *call_, *grid_, *udpHost_;
    QComboBox *audioIn_, *audioOut_, *rigModel_, *port_, *ptt_, *pttPort_, *baud_;
    QSpinBox *fontPt_, *udpPort_, *retries_, *fMin_, *fMax_;
    QCheckBox *udpOn_, *ap_, *pskOn_;
    QComboBox* language_ = nullptr;
    QLineEdit* pskAntenna_ = nullptr;
    QCheckBox* ntpOn_ = nullptr;
    QLineEdit* ntpServer_ = nullptr;
    class QLabel* pairLabel_ = nullptr;
    QCheckBox *alDxcc_, *alDxccBand_, *alGrid_, *alGridBand_, *alCall_, *alCallBand_, *alNotify_;
    class QListWidget* logs_ = nullptr;
    QCheckBox *lotwOn_, *qrzOn_;
    QComboBox* lotwLoc_;
    QLineEdit *tqslPath_, *qrzKey_;
};
