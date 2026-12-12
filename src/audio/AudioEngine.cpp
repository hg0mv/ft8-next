// SPDX-License-Identifier: GPL-3.0-or-later
#include "AudioEngine.h"

#if defined(FT8NEXT_AUDIO_PIPEWIRE)
#include "PipeWireAudio.h"
#elif defined(FT8NEXT_AUDIO_QT)
#include "QtAudioEngine.h"
#else
#error "No audio backend selected (FT8NEXT_AUDIO_PIPEWIRE or FT8NEXT_AUDIO_QT)"
#endif

#include <QMetaObject>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>

namespace {

constexpr double kPi = 3.14159265358979323846;

// Streaming windowed-sinc resampler, used when the device hands us audio at a
// rate other than the one we asked for (some setups disable the converter,
// and WASAPI shared mode only offers the device's own rate).
class StreamResampler {
public:
    void configure(int inRate, int outRate)
    {
        if (inRate == in_ && outRate == out_)
            return;
        in_ = inRate;
        out_ = outRate;
        step_ = double(inRate) / outRate;
        fc_ = 0.45 * std::min(1.0, double(outRate) / inRate);   // cycles per input sample
        buf_.assign(kHalf, 0.0f);
        pos_ = kHalf;
    }
    bool active() const { return in_ > 0 && in_ != out_; }

    template <typename Sink>
    void process(const float* x, size_t n, size_t stride, Sink&& sink)
    {
        for (size_t i = 0; i < n; ++i)
            buf_.push_back(x[i * stride]);
        while (pos_ + kHalf + 1 < buf_.size()) {
            const long c = static_cast<long>(pos_);
            const double frac = pos_ - c;
            double acc = 0;
            for (int k = -kHalf + 1; k <= kHalf; ++k) {
                const double t = k - frac;
                const double sinc = t == 0 ? 2 * fc_ : std::sin(2 * kPi * fc_ * t) / (kPi * t);
                const double w = 0.5 * (1 + std::cos(kPi * t / kHalf));
                acc += buf_[c + k] * sinc * w;
            }
            sink(static_cast<float>(acc));
            pos_ += step_;
        }
        const size_t drop = static_cast<size_t>(pos_) > 4 * kHalf ? static_cast<size_t>(pos_) - 2 * kHalf : 0;
        if (drop) {
            buf_.erase(buf_.begin(), buf_.begin() + static_cast<long>(drop));
            pos_ -= drop;
        }
    }

private:
    static constexpr int kHalf = 32;
    int in_ = 0, out_ = 0;
    double step_ = 1, fc_ = 0.45, pos_ = kHalf;
    std::vector<float> buf_;
};

} // namespace

struct AudioEngine::Shared {
    // Capture ring buffer (60 s at 12 kHz) with a time reference.
    static constexpr int kRing = 60 * AudioEngine::kRxRate;
    mutable std::mutex rxMutex;
    std::vector<float> ring = std::vector<float>(kRing, 0.0f);
    int64_t written = 0;          // total samples ever written
    int64_t refSample = -1;       // sample index ...
    double refUtcMs = 0;          // ... and the wall-clock time it was captured
    StreamResampler rxResampler;
    float peak = 0;
    int peakCount = 0;

    // Playback
    std::mutex txMutex;
    std::vector<float> tx;
    size_t txPos = 0;
    float txGain = 1.0f;
};

AudioEngine::AudioEngine(QObject* parent) : QObject(parent), s_(std::make_unique<Shared>()) {}

AudioEngine::~AudioEngine() = default;

AudioEngine* AudioEngine::create(QObject* parent)
{
#if defined(FT8NEXT_AUDIO_PIPEWIRE)
    return new PipeWireAudio(parent);
#else
    return new QtAudioEngine(parent);
#endif
}

QString AudioEngine::systemName()
{
#if defined(FT8NEXT_AUDIO_PIPEWIRE)
    return QStringLiteral("PipeWire");
#elif defined(Q_OS_WIN)
    return QStringLiteral("Windows (WASAPI)");
#else
    return QStringLiteral("Qt Multimedia");
#endif
}

double AudioEngine::nowUtcMs()
{
    using namespace std::chrono;
    return static_cast<double>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

void AudioEngine::setCaptureRate(int rate)
{
    {
        std::lock_guard<std::mutex> lock(s_->rxMutex);
        s_->rxResampler.configure(rate, kRxRate);
        s_->refSample = -1;
    }
    rxNegotiatedRate_.store(rate);
}

void AudioEngine::resetCaptureClock()
{
    std::lock_guard<std::mutex> lock(s_->rxMutex);
    s_->refSample = -1;
}

void AudioEngine::pushCaptured(const float* samples, size_t frames, size_t stride, double t)
{
    auto* d = s_.get();
    float peak = 0;
    {
        std::lock_guard<std::mutex> lock(d->rxMutex);
        auto put = [&](float v) {
            d->ring[d->written % Shared::kRing] = v;
            ++d->written;
            peak = std::max(peak, std::fabs(v));
        };
        if (d->rxResampler.active())
            d->rxResampler.process(samples, frames, stride, put);
        else
            for (size_t i = 0; i < frames; ++i)
                put(samples[i * stride]);   // first channel
        // The last sample of this buffer was captured "now".
        // Smooth the reference to avoid jitter from scheduling.
        const int64_t last = d->written - 1;
        if (last >= 0) {
            if (d->refSample < 0) {
                d->refSample = last;
                d->refUtcMs = t;
            } else {
                const double predicted = d->refUtcMs + (last - d->refSample) * 1000.0 / kRxRate;
                d->refUtcMs = predicted + 0.01 * (t - predicted);
                d->refSample = last;
            }
        }
        d->peak = std::max(d->peak, peak);
        if (++d->peakCount >= 8) {
            inputLevelDb_.store(20.0f * std::log10(std::max(d->peak, 1e-6f)));
            d->peak = 0;
            d->peakCount = 0;
        }
    }
}

void AudioEngine::renderPlayback(float* dst, size_t frames, int channels)
{
    const int ch = std::max(1, channels);
    bool finished = false;
    {
        std::lock_guard<std::mutex> lock(s_->txMutex);
        for (size_t i = 0; i < frames; ++i) {
            const float v = s_->txPos < s_->tx.size() ? s_->tx[s_->txPos++] * s_->txGain : 0.0f;
            for (int c = 0; c < ch; ++c)
                dst[i * ch + c] = v;   // same signal on every channel
        }
        if (playing_.load() && s_->txPos >= s_->tx.size()) {
            finished = true;
            playing_.store(false);
        }
    }
    if (finished)
        QMetaObject::invokeMethod(this, "playbackFinished", Qt::QueuedConnection);
}

int AudioEngine::readCaptured(int64_t utcStartMs, int count, std::vector<float>& out) const
{
    std::lock_guard<std::mutex> lock(s_->rxMutex);
    out.assign(count, 0.0f);
    if (s_->refSample < 0)
        return count;
    const int64_t first =
        s_->refSample + static_cast<int64_t>(std::llround((utcStartMs - s_->refUtcMs) * kRxRate / 1000.0));
    int missing = 0;
    for (int i = 0; i < count; ++i) {
        const int64_t k = first + i;
        if (k < 0 || k >= s_->written || k < s_->written - Shared::kRing) {
            ++missing;
            continue;
        }
        out[i] = s_->ring[k % Shared::kRing];
    }
    return missing;
}

void AudioEngine::latestSamples(int n, std::vector<float>& out) const
{
    std::lock_guard<std::mutex> lock(s_->rxMutex);
    out.assign(n, 0.0f);
    for (int i = 0; i < n; ++i) {
        const int64_t k = s_->written - n + i;
        if (k >= 0)
            out[i] = s_->ring[k % Shared::kRing];
    }
}

void AudioEngine::play(std::vector<float> samples, float gain)
{
    std::lock_guard<std::mutex> lock(s_->txMutex);
    s_->tx = std::move(samples);
    s_->txPos = 0;
    s_->txGain = gain;
    playing_.store(true);
}

void AudioEngine::setPlaybackGain(float gain)
{
    std::lock_guard<std::mutex> lock(s_->txMutex);
    s_->txGain = gain;
}

void AudioEngine::stopPlayback()
{
    std::lock_guard<std::mutex> lock(s_->txMutex);
    s_->tx.clear();
    s_->txPos = 0;
    playing_.store(false);
}
