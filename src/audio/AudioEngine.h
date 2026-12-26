// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - sound input and output, independent of the platform's audio
// system: device discovery with hot-plug, 12 kHz mono capture with UTC time
// stamps, and mono playback. The capture ring buffer, resampling, level meter
// and the transmit buffer live here; a backend (PipeWire on Linux, Qt
// Multimedia / WASAPI on Windows) only moves samples in and out.
#pragma once

#include <QObject>
#include <QString>
#include <QVector>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

struct AudioDevice {
    uint32_t id = 0;
    QString name;          // stable across reboots, used in settings (PipeWire node.name, Windows endpoint id)
    QString description;   // human readable
    bool isSource = false;
    int alsaCard = -1;     // Linux: ALSA card number, for matching with the rig's USB port
};

class AudioEngine : public QObject {
    Q_OBJECT
public:
    static constexpr int kRxRate = 12000;
    static constexpr int kTxRate = 48000;

    // The audio system of this platform.
    static AudioEngine* create(QObject* parent = nullptr);
    // Short name of the audio system ("PipeWire", "Windows (WASAPI)").
    static QString systemName();

    ~AudioEngine() override;

    bool isConnected() const { return connected_; }
    QString lastError() const { return error_; }
    virtual QVector<AudioDevice> devices() const = 0;
    // Name of the system's default output device, empty if not known.
    virtual QString defaultOutput() const = 0;

    // Empty name = system default device.
    virtual void startCapture(const QString& name) = 0;
    virtual void startPlayback(const QString& name) = 0;

    // Copy captured audio for the wall-clock interval [utcStartMs, utcStartMs + count/12000 s).
    // Missing samples are zero. Returns the number of missing samples.
    int readCaptured(int64_t utcStartMs, int count, std::vector<float>& out) const;

    // Copy the most recent n captured samples (for the waterfall).
    void latestSamples(int n, std::vector<float>& out) const;

    // Queue mono samples at playbackRate() for transmission; replaces anything pending.
    void play(std::vector<float> samples, float gain);
    void stopPlayback();
    // Change the level of the sound already playing (TX level wizard).
    void setPlaybackGain(float gain);
    bool isPlaying() const { return playing_.load(); }

    float inputLevelDb() const { return inputLevelDb_.load(); }

    // Formats actually negotiated with the audio system (0 = not yet known).
    int captureDeviceRate() const { return rxNegotiatedRate_.load(); }
    int playbackRate() const { return txNegotiatedRate_.load() > 0 ? txNegotiatedRate_.load() : kTxRate; }

signals:
    void devicesChanged();
    void error(const QString& message);
    void playbackFinished();
    void formatInfo(const QString& message);

protected:
    explicit AudioEngine(QObject* parent = nullptr);

    // For backends, callable from their audio thread.
    // The capture device delivers `rate` Hz; restarts the time reference.
    void setCaptureRate(int rate);
    // Interleaved frames; the first channel is used. `nowUtcMs` is when the last frame was captured.
    void pushCaptured(const float* samples, size_t frames, size_t stride, double nowUtcMs);
    // Forget the time reference (new stream).
    void resetCaptureClock();
    // Fill `frames` interleaved frames of `channels` with the transmit signal (silence when idle).
    void renderPlayback(float* dst, size_t frames, int channels);
    void setPlaybackRate(int rate) { txNegotiatedRate_.store(rate); }

    static double nowUtcMs();

    bool connected_ = false;
    QString error_;

private:
    struct Shared;
    std::unique_ptr<Shared> s_;
    std::atomic<bool> playing_{false};
    std::atomic<float> inputLevelDb_{-120.0f};
    std::atomic<int> rxNegotiatedRate_{0};
    std::atomic<int> txNegotiatedRate_{0};
};
