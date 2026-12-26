// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - TX level wizard: finds the audio drive just below the point
// where the radio's ALC starts to act, using the rig's own meters over CAT.
#pragma once

#include "core/txlevel.hpp"
#include "rig/RigControl.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QTimer>

#include <memory>
#include <vector>

class QLabel;
class QProgressBar;
class QPushButton;
class QSlider;
class AudioEngine;

class TxLevelWizard : public QDialog {
    Q_OBJECT
public:
    QString statusMessage() const;
    TxLevelWizard(AudioEngine* audio, RigControl* rig, double txFreqHz, double currentDb, QWidget* parent = nullptr);
    ~TxLevelWizard() override;

    double levelDb() const;

protected:
    void reject() override;
    void showEvent(QShowEvent* e) override;

signals:
    void told(const QString& text);

private:
    void startAuto();
    void startManual();
    void stopCarrier();
    void step();
    void onMeters(const RigMeters& m);
    void finishSearch();
    void setGain(double db);
    void updateLevelLabel();
    void fitLabels();
    void tell(const QString& text);

    AudioEngine* audio_;
    RigControl* rig_;
    double txFreq_;

    QLabel* intro_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* levelLabel_ = nullptr;
    QLabel* powerLabel_ = nullptr;
    QLabel* swrLabel_ = nullptr;
    QProgressBar* alcBar_ = nullptr;
    QProgressBar* powerBar_ = nullptr;
    QProgressBar* progress_ = nullptr;
    QSlider* level_ = nullptr;
    QPushButton* autoBtn_ = nullptr;
    QPushButton* manualBtn_ = nullptr;
    QPushButton* stopBtn_ = nullptr;
    QPushButton* applyBtn_ = nullptr;

    std::unique_ptr<ft8::TxLevelSearch> search_;
    QTimer stepTimer_;
    QTimer safety_;
    QElapsedTimer sinceStep_;
    bool carrier_ = false;
    bool manual_ = false;
    double peakPower_ = 0;
    // Readings collected during the current step (after it has settled).
    std::vector<RigMeters> readings_;
};
