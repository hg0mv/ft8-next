// SPDX-License-Identifier: GPL-3.0-or-later
#include "QtAudioEngine.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QAudioSource>
#include <QIODevice>
#include <QMediaDevices>
#include <QMetaObject>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

float sampleToFloat(const char* p, QAudioFormat::SampleFormat f)
{
    switch (f) {
    case QAudioFormat::UInt8:
        return (static_cast<unsigned char>(*p) - 128) / 128.0f;
    case QAudioFormat::Int16: {
        int16_t v;
        std::memcpy(&v, p, sizeof v);
        return v / 32768.0f;
    }
    case QAudioFormat::Int32: {
        int32_t v;
        std::memcpy(&v, p, sizeof v);
        return static_cast<float>(v / 2147483648.0);
    }
    case QAudioFormat::Float: {
        float v;
        std::memcpy(&v, p, sizeof v);
        return v;
    }
    default:
        return 0.0f;
    }
}

void floatToSample(float x, char* p, QAudioFormat::SampleFormat f)
{
    x = std::clamp(x, -1.0f, 1.0f);
    switch (f) {
    case QAudioFormat::UInt8:
        *p = static_cast<char>(static_cast<unsigned char>(std::lround(x * 127.0f) + 128));
        break;
    case QAudioFormat::Int16: {
        const int16_t v = static_cast<int16_t>(std::lround(x * 32767.0f));
        std::memcpy(p, &v, sizeof v);
        break;
    }
    case QAudioFormat::Int32: {
        const int32_t v = static_cast<int32_t>(std::llround(x * 2147483647.0));
        std::memcpy(p, &v, sizeof v);
        break;
    }
    case QAudioFormat::Float:
        std::memcpy(p, &x, sizeof x);
        break;
    default:
        break;
    }
}

QString formatName(QAudioFormat::SampleFormat f)
{
    switch (f) {
    case QAudioFormat::UInt8: return QStringLiteral("8 bit");
    case QAudioFormat::Int16: return QStringLiteral("16 bit");
    case QAudioFormat::Int32: return QStringLiteral("32 bit");
    case QAudioFormat::Float: return QStringLiteral("float");
    default: return QStringLiteral("?");
    }
}

QAudioDevice findDevice(const QString& name, bool input)
{
    const QList<QAudioDevice> list = input ? QMediaDevices::audioInputs() : QMediaDevices::audioOutputs();
    for (const QAudioDevice& d : list)
        if (QString::fromUtf8(d.id()) == name)
            return d;
    return input ? QMediaDevices::defaultAudioInput() : QMediaDevices::defaultAudioOutput();
}

// The first format the device takes: ours (mono float at `rate`), then the
// device's own rate and channels as float, then whatever it prefers.
QAudioFormat chooseFormat(const QAudioDevice& dev, int rate)
{
    QAudioFormat want;
    want.setSampleRate(rate);
    want.setChannelCount(1);
    want.setSampleFormat(QAudioFormat::Float);
    if (dev.isFormatSupported(want))
        return want;
    QAudioFormat pref = dev.preferredFormat();
    QAudioFormat f = pref;
    f.setSampleFormat(QAudioFormat::Float);
    if (dev.isFormatSupported(f))
        return f;
    return pref;
}

} // namespace

// Receives captured bytes from QAudioSource (push mode) and feeds the ring buffer.
class QtCaptureDevice : public QIODevice {
public:
    QtCaptureDevice(QtAudioEngine* engine, const QAudioFormat& f, QObject* parent)
        : QIODevice(parent), engine_(engine), format_(f)
    {
        open(QIODevice::WriteOnly);
    }
    bool isSequential() const override { return true; }

protected:
    qint64 readData(char*, qint64) override { return -1; }
    qint64 writeData(const char* data, qint64 len) override
    {
        const double now = QtAudioEngine::nowUtcMs();
        pending_.insert(pending_.end(), data, data + len);
        const int bpf = format_.bytesPerFrame();
        if (bpf <= 0)
            return len;
        const size_t frames = pending_.size() / static_cast<size_t>(bpf);
        if (frames == 0)
            return len;
        mono_.resize(frames);
        for (size_t i = 0; i < frames; ++i)   // first channel only
            mono_[i] = sampleToFloat(pending_.data() + i * bpf, format_.sampleFormat());
        pending_.erase(pending_.begin(), pending_.begin() + static_cast<long>(frames * bpf));
        engine_->pushCaptured(mono_.data(), frames, 1, now);
        return len;
    }

private:
    QtAudioEngine* engine_;
    QAudioFormat format_;
    std::vector<char> pending_;
    std::vector<float> mono_;
};

// Hands the transmit signal (or silence) to QAudioSink (pull mode). The sink
// keeps running between transmissions, so starting one has no device latency.
class QtPlaybackDevice : public QIODevice {
public:
    QtPlaybackDevice(QtAudioEngine* engine, const QAudioFormat& f, QObject* parent)
        : QIODevice(parent), engine_(engine), format_(f)
    {
        open(QIODevice::ReadOnly);
    }
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return (1 << 20) + QIODevice::bytesAvailable(); }

protected:
    qint64 writeData(const char*, qint64) override { return -1; }
    qint64 readData(char* data, qint64 maxlen) override
    {
        const int bpf = format_.bytesPerFrame();
        const int bps = format_.bytesPerSample();
        const int ch = std::max(1, format_.channelCount());
        if (bpf <= 0 || maxlen < bpf)
            return 0;
        const size_t frames = static_cast<size_t>(maxlen / bpf);
        buf_.resize(frames * static_cast<size_t>(ch));
        engine_->renderPlayback(buf_.data(), frames, ch);
        for (size_t i = 0; i < buf_.size(); ++i)
            floatToSample(buf_[i], data + i * bps, format_.sampleFormat());
        return static_cast<qint64>(frames) * bpf;
    }

private:
    QtAudioEngine* engine_;
    QAudioFormat format_;
    std::vector<float> buf_;
};

// Owns the streams; lives on the audio thread.
class QtAudioIo : public QObject {
    Q_OBJECT
public:
    explicit QtAudioIo(QtAudioEngine* engine) : engine_(engine) {}
    ~QtAudioIo() override { stopAll(); }

public slots:
    void startCapture(const QString& name)
    {
        stopCapture();
        const QAudioDevice dev = findDevice(name, true);
        if (dev.isNull()) {
            report(QObject::tr("Nincs hangbemenet."), true);
            return;
        }
        const QAudioFormat f = chooseFormat(dev, AudioEngine::kRxRate);
        engine_->setCaptureRate(f.sampleRate());
        source_ = new QAudioSource(dev, f, this);
        source_->setBufferSize(f.bytesPerFrame() * f.sampleRate() / 10);   // 100 ms chunks: accurate time stamps
        capDev_ = new QtCaptureDevice(engine_, f, this);
        connect(source_, &QAudioSource::stateChanged, this, [this, desc = dev.description()](QAudio::State) {
            if (source_ && source_->error() != QAudio::NoError)
                report(QObject::tr("Hangbemenet hiba (%1): %2").arg(desc, errorText(source_->error())), true);
        });
        source_->start(capDev_);
        QString msg = QObject::tr("Vétel: %1 Hz, %2 csatorna").arg(f.sampleRate()).arg(f.channelCount());
        if (f.sampleRate() != AudioEngine::kRxRate)
            msg += QObject::tr(" (átmintavételezés %1 Hz-re)").arg(AudioEngine::kRxRate);
        if (f.sampleFormat() != QAudioFormat::Float)
            msg += QObject::tr(" – FIGYELEM: nem lebegőpontos formátum (%1)").arg(formatName(f.sampleFormat()));
        report(msg, false);
    }

    void startPlayback(const QString& name)
    {
        stopPlayback();
        const QAudioDevice dev = findDevice(name, false);
        if (dev.isNull()) {
            report(QObject::tr("Nincs hangkimenet."), true);
            return;
        }
        const QAudioFormat f = chooseFormat(dev, AudioEngine::kTxRate);
        engine_->setPlaybackRate(f.sampleRate());
        sink_ = new QAudioSink(dev, f, this);
        sink_->setBufferSize(f.bytesPerFrame() * f.sampleRate() / 10);   // 100 ms: short TX latency
        playDev_ = new QtPlaybackDevice(engine_, f, this);
        connect(sink_, &QAudioSink::stateChanged, this, [this, desc = dev.description()](QAudio::State) {
            if (sink_ && sink_->error() != QAudio::NoError)
                report(QObject::tr("Hangkimenet hiba (%1): %2").arg(desc, errorText(sink_->error())), true);
        });
        sink_->start(playDev_);
        if (qEnvironmentVariableIsSet("FT8NEXT_AUDIO_DEBUG"))
            qInfo("audio: playback buffer %.0f ms", 1000.0 * sink_->bufferSize() / f.bytesPerFrame() / f.sampleRate());
        report(QObject::tr("Adás: %1 Hz, %2 csatorna").arg(f.sampleRate()).arg(f.channelCount()), false);
    }

    void stopAll()
    {
        stopCapture();
        stopPlayback();
    }

private:
    void stopCapture()
    {
        if (source_) {
            source_->stop();
            delete source_;
            source_ = nullptr;
        }
        delete capDev_;
        capDev_ = nullptr;
        engine_->resetCaptureClock();
    }

    void stopPlayback()
    {
        if (sink_) {
            sink_->stop();
            delete sink_;
            sink_ = nullptr;
        }
        delete playDev_;
        playDev_ = nullptr;
    }

    static QString errorText(QAudio::Error e)
    {
        switch (e) {
        case QAudio::OpenError: return QObject::tr("az eszköz nem nyitható meg");
        case QAudio::IOError: return QObject::tr("írási/olvasási hiba");
        case QAudio::FatalError: return QObject::tr("az eszköz nem érhető el");
        default: return QString::number(static_cast<int>(e));
        }
    }

    void report(const QString& msg, bool isError)
    {
        QtAudioEngine* e = engine_;
        QMetaObject::invokeMethod(e, [e, msg, isError] {
            if (isError)
                emit e->error(msg);
            else
                emit e->formatInfo(msg);
        }, Qt::QueuedConnection);
    }

    QtAudioEngine* engine_;
    QAudioSource* source_ = nullptr;
    QAudioSink* sink_ = nullptr;
    QtCaptureDevice* capDev_ = nullptr;
    QtPlaybackDevice* playDev_ = nullptr;
};

QtAudioEngine::QtAudioEngine(QObject* parent) : AudioEngine(parent)
{
    media_ = new QMediaDevices(this);
    connect(media_, &QMediaDevices::audioInputsChanged, this, &AudioEngine::devicesChanged);
    connect(media_, &QMediaDevices::audioOutputsChanged, this, &AudioEngine::devicesChanged);
    io_ = new QtAudioIo(this);
    io_->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, io_, &QObject::deleteLater);
    thread_.setObjectName("ft8next-audio");
    thread_.start(QThread::TimeCriticalPriority);
    connected_ = !QMediaDevices::audioInputs().isEmpty() || !QMediaDevices::audioOutputs().isEmpty();
    if (!connected_)
        error_ = tr("Nem található hangeszköz.");
    // Tell the main window the device list is ready (as PipeWire does once its registry is read).
    QMetaObject::invokeMethod(this, "devicesChanged", Qt::QueuedConnection);
}

QtAudioEngine::~QtAudioEngine()
{
    QMetaObject::invokeMethod(io_, "stopAll", Qt::BlockingQueuedConnection);
    thread_.quit();
    thread_.wait();
}

QString QtAudioEngine::defaultOutput() const
{
    return QString::fromUtf8(QMediaDevices::defaultAudioOutput().id());
}

QVector<AudioDevice> QtAudioEngine::devices() const
{
    QVector<AudioDevice> out;
    uint32_t n = 0;
    auto add = [&](const QList<QAudioDevice>& list, bool source) {
        for (const QAudioDevice& d : list) {
            AudioDevice a;
            a.id = n++;
            a.name = QString::fromUtf8(d.id());
            a.description = d.description();
            a.isSource = source;
            out.push_back(a);
        }
    };
    add(QMediaDevices::audioInputs(), true);
    add(QMediaDevices::audioOutputs(), false);
    std::sort(out.begin(), out.end(), [](const AudioDevice& a, const AudioDevice& b) { return a.description < b.description; });
    return out;
}

void QtAudioEngine::startCapture(const QString& name)
{
    QMetaObject::invokeMethod(io_, "startCapture", Qt::QueuedConnection, Q_ARG(QString, name));
}

void QtAudioEngine::startPlayback(const QString& name)
{
    QMetaObject::invokeMethod(io_, "startPlayback", Qt::QueuedConnection, Q_ARG(QString, name));
}

#include "QtAudioEngine.moc"
