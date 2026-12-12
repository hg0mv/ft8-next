// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - audio backend on Qt Multimedia (WASAPI on Windows). The streams
// run on a thread of their own, so a busy user interface cannot delay the
// capture time stamps or starve the transmitter.
#pragma once

#include "AudioEngine.h"

#include <QThread>

class QMediaDevices;
class QtAudioIo;

class QtAudio : public AudioEngine {
    Q_OBJECT
public:
    explicit QtAudio(QObject* parent = nullptr);
    ~QtAudio() override;

    QVector<AudioDevice> devices() const override;
    void startCapture(const QString& name) override;
    void startPlayback(const QString& name) override;

private:
    friend class QtAudioIo;
    friend class QtCaptureDevice;
    friend class QtPlaybackDevice;

    QMediaDevices* media_ = nullptr;
    QThread thread_;
    QtAudioIo* io_ = nullptr;
};
