// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - native PipeWire audio: device discovery with hot-plug,
// 12 kHz mono capture with UTC time stamps, and 48 kHz mono playback.
#pragma once

#include <QObject>
#include <QString>
#include <QVector>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

struct AudioDevice {
    uint32_t id = 0;
    QString name;          // node.name: stable across reboots, used in settings
    QString description;   // human readable
    bool isSource = false;
    int alsaCard = -1;     // ALSA card number, for matching with the rig's USB port
};

class PipeWireAudio : public QObject {
    Q_OBJECT
public:
    static constexpr int kRxRate = 12000;
    static constexpr int kTxRate = 48000;

    explicit PipeWireAudio(QObject* parent = nullptr);
    ~PipeWireAudio() override;

    bool isConnected() const { return connected_; }
    QString lastError() const { return error_; }
    QVector<AudioDevice> devices() const;

    // Empty name = system default device.
    void startCapture(const QString& nodeName);
    void startPlayback(const QString& nodeName);

    // Copy captured audio for the wall-clock interval [utcStartMs, utcStartMs + count/12000 s).
    // Missing samples are zero. Returns the number of missing samples.
    int readCaptured(int64_t utcStartMs, int count, std::vector<float>& out) const;

    // Copy the most recent n captured samples (for the waterfall).
    void latestSamples(int n, std::vector<float>& out) const;

    // Queue mono 48 kHz samples for transmission; replaces anything pending.
    void play(std::vector<float> samples, float gain);
    void stopPlayback();
    // Change the level of the sound already playing (TX level wizard).
    void setPlaybackGain(float gain);
    bool isPlaying() const { return playing_.load(); }

    float inputLevelDb() const { return inputLevelDb_.load(); }

    // Formats actually negotiated with PipeWire (0 = not yet known).
    int captureDeviceRate() const { return rxNegotiatedRate_.load(); }
    int playbackRate() const { return txNegotiatedRate_.load() > 0 ? txNegotiatedRate_.load() : kTxRate; }

signals:
    void devicesChanged();
    void error(const QString& message);
    void playbackFinished();
    void formatInfo(const QString& message);

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
    bool connected_ = false;
    QString error_;
    std::atomic<bool> playing_{false};
    std::atomic<float> inputLevelDb_{-120.0f};
    std::atomic<int> rxNegotiatedRate_{0};
    std::atomic<int> txNegotiatedRate_{0};

    friend struct PipeWireCallbacks;
};
