// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - native PipeWire audio backend (Linux).
#pragma once

#include "AudioEngine.h"

#include <memory>

class PipeWireAudio : public AudioEngine {
    Q_OBJECT
public:
    explicit PipeWireAudio(QObject* parent = nullptr);
    ~PipeWireAudio() override;

    QVector<AudioDevice> devices() const override;
    QString defaultOutput() const override;
    void startCapture(const QString& nodeName) override;
    void startPlayback(const QString& nodeName) override;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;

    friend struct PipeWireCallbacks;
};
