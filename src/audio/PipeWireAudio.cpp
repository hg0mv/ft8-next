// SPDX-License-Identifier: GPL-3.0-or-later
#include "PipeWireAudio.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>

#include <pipewire/extensions/metadata.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/utils/dict.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>


struct PipeWireAudio::Impl {
    pw_thread_loop* loop = nullptr;
    pw_context* context = nullptr;
    pw_core* core = nullptr;
    pw_registry* registry = nullptr;
    spa_hook registryListener{};
    spa_hook coreListener{};
    pw_metadata* metadata = nullptr;   // "default": which devices are the system's
    spa_hook metadataListener{};
    QString defaultSink;               // guarded by devMutex

    pw_stream* capture = nullptr;
    spa_hook captureListener{};
    pw_stream* playback = nullptr;
    spa_hook playbackListener{};

    mutable std::mutex devMutex;
    std::map<uint32_t, AudioDevice> devices;
    std::map<uint32_t, uint32_t> nodeDevice;   // node id -> device id
    std::map<uint32_t, int> deviceCard;        // device id -> ALSA card

    // Negotiated formats
    // Written in param_changed, read in process: both run on the PipeWire thread.
    int rxChannels = 1;
    int txChannels = 1;
};

struct PipeWireCallbacks {
    static int metadataProperty(void* data, uint32_t, const char* key, const char*, const char* value)
    {
        auto* self = static_cast<PipeWireAudio*>(data);
        if (key && std::string(key) != "default.audio.sink")
            return 0;
        // The value is JSON: {"name":"alsa_output..."}; no key or value: cleared.
        const QString name = value ? QJsonDocument::fromJson(value).object().value("name").toString() : QString();
        {
            std::lock_guard<std::mutex> lock(self->d_->devMutex);
            if (self->d_->defaultSink == name)
                return 0;
            self->d_->defaultSink = name;
        }
        QMetaObject::invokeMethod(self, "devicesChanged", Qt::QueuedConnection);
        return 0;
    }

    static void registryGlobal(void* data, uint32_t id, uint32_t, const char* type, uint32_t, const spa_dict* props)
    {
        auto* self = static_cast<PipeWireAudio*>(data);
        if (!props)
            return;
        if (std::string(type) == PW_TYPE_INTERFACE_Metadata) {
            const char* which = spa_dict_lookup(props, "metadata.name");
            auto* d = self->d_.get();
            if (which && std::string(which) == "default" && !d->metadata) {
                d->metadata = static_cast<pw_metadata*>(
                    pw_registry_bind(d->registry, id, type, PW_VERSION_METADATA, 0));
                static const pw_metadata_events kMetadataEvents = [] {
                    pw_metadata_events e{};
                    e.version = PW_VERSION_METADATA_EVENTS;
                    e.property = PipeWireCallbacks::metadataProperty;
                    return e;
                }();
                if (d->metadata)
                    pw_metadata_add_listener(d->metadata, &d->metadataListener, &kMetadataEvents, self);
            }
            return;
        }
        auto cardOf = [&]() {
            for (const char* key : {"api.alsa.card", "alsa.card", "api.alsa.pcm.card"})
                if (const char* v = spa_dict_lookup(props, key))
                    return std::atoi(v);
            return -1;
        };
        if (std::string(type) == PW_TYPE_INTERFACE_Device) {
            const int card = cardOf();
            if (card >= 0) {
                std::lock_guard<std::mutex> lock(self->d_->devMutex);
                self->d_->deviceCard[id] = card;
            }
            return;
        }
        if (std::string(type) != PW_TYPE_INTERFACE_Node)
            return;
        const char* cls = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
        if (!cls)
            return;
        const std::string c = cls;
        const bool source = c.rfind("Audio/Source", 0) == 0 || c == "Audio/Duplex";
        const bool sink = c.rfind("Audio/Sink", 0) == 0 || c == "Audio/Duplex";
        if (!source && !sink)
            return;
        AudioDevice dev;
        dev.id = id;
        const char* name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
        const char* desc = spa_dict_lookup(props, PW_KEY_NODE_DESCRIPTION);
        dev.name = QString::fromUtf8(name ? name : "");
        dev.description = QString::fromUtf8(desc ? desc : (name ? name : "?"));
        dev.isSource = source;
        dev.alsaCard = cardOf();
        {
            std::lock_guard<std::mutex> lock(self->d_->devMutex);
            if (const char* devId = spa_dict_lookup(props, PW_KEY_DEVICE_ID))
                self->d_->nodeDevice[id] = static_cast<uint32_t>(std::atoi(devId));
            self->d_->devices[id] = dev;
        }
        QMetaObject::invokeMethod(self, "devicesChanged", Qt::QueuedConnection);
    }

    static void registryRemove(void* data, uint32_t id)
    {
        auto* self = static_cast<PipeWireAudio*>(data);
        bool removed = false;
        {
            std::lock_guard<std::mutex> lock(self->d_->devMutex);
            removed = self->d_->devices.erase(id) > 0;
            self->d_->nodeDevice.erase(id);
            self->d_->deviceCard.erase(id);
        }
        if (removed)
            QMetaObject::invokeMethod(self, "devicesChanged", Qt::QueuedConnection);
    }

    static void coreError(void* data, uint32_t id, int, int res, const char* message)
    {
        auto* self = static_cast<PipeWireAudio*>(data);
        if (id != PW_ID_CORE)
            return;
        const QString msg = QString("PipeWire: %1 (%2)").arg(QString::fromUtf8(message)).arg(res);
        QMetaObject::invokeMethod(self, [self, msg] { emit self->error(msg); }, Qt::QueuedConnection);
    }

    static void captureProcess(void* data)
    {
        auto* self = static_cast<PipeWireAudio*>(data);
        auto* d = self->d_.get();
        pw_buffer* b = pw_stream_dequeue_buffer(d->capture);
        if (!b)
            return;
        spa_buffer* buf = b->buffer;
        if (buf->datas[0].data && buf->datas[0].chunk) {
            const auto* s = reinterpret_cast<const float*>(static_cast<const uint8_t*>(buf->datas[0].data) +
                                                           buf->datas[0].chunk->offset);
            const int ch = std::max(1, d->rxChannels);
            const uint32_t frames = buf->datas[0].chunk->size / sizeof(float) / static_cast<uint32_t>(ch);
            self->pushCaptured(s, frames, static_cast<size_t>(ch), PipeWireAudio::nowUtcMs());
        }
        pw_stream_queue_buffer(d->capture, b);
    }

    static bool parseFormat(const spa_pod* param, spa_audio_info_raw& raw)
    {
        uint32_t mediaType = 0, mediaSubtype = 0;
        if (!param || spa_format_parse(param, &mediaType, &mediaSubtype) < 0)
            return false;
        if (mediaType != SPA_MEDIA_TYPE_audio || mediaSubtype != SPA_MEDIA_SUBTYPE_raw)
            return false;
        raw = spa_audio_info_raw{};
        return spa_format_audio_raw_parse(param, &raw) >= 0;
    }

    static void captureParamChanged(void* data, uint32_t id, const spa_pod* param)
    {
        auto* self = static_cast<PipeWireAudio*>(data);
        spa_audio_info_raw raw{};
        if (id != SPA_PARAM_Format || !parseFormat(param, raw))
            return;
        auto* d = self->d_.get();
        d->rxChannels = static_cast<int>(std::max(1u, raw.channels));
        self->setCaptureRate(static_cast<int>(raw.rate));
        QString msg = QObject::tr("Vétel: %1 Hz, %2 csatorna").arg(raw.rate).arg(raw.channels);
        if (raw.rate != PipeWireAudio::kRxRate)
            msg += QObject::tr(" (átmintavételezés %1 Hz-re)").arg(PipeWireAudio::kRxRate);
        if (raw.format != SPA_AUDIO_FORMAT_F32)
            msg += QObject::tr(" – FIGYELEM: nem lebegőpontos formátum (%1)").arg(raw.format);
        QMetaObject::invokeMethod(self, [self, msg] { emit self->formatInfo(msg); }, Qt::QueuedConnection);
    }

    static void playbackParamChanged(void* data, uint32_t id, const spa_pod* param)
    {
        auto* self = static_cast<PipeWireAudio*>(data);
        spa_audio_info_raw raw{};
        if (id != SPA_PARAM_Format || !parseFormat(param, raw))
            return;
        self->d_->txChannels = static_cast<int>(std::max(1u, raw.channels));
        self->setPlaybackRate(static_cast<int>(raw.rate));
        const QString msg = QObject::tr("Adás: %1 Hz, %2 csatorna").arg(raw.rate).arg(raw.channels);
        QMetaObject::invokeMethod(self, [self, msg] { emit self->formatInfo(msg); }, Qt::QueuedConnection);
    }

    static void playbackProcess(void* data)
    {
        auto* self = static_cast<PipeWireAudio*>(data);
        auto* d = self->d_.get();
        pw_buffer* b = pw_stream_dequeue_buffer(d->playback);
        if (!b)
            return;
        spa_buffer* buf = b->buffer;
        auto* dst = static_cast<float*>(buf->datas[0].data);
        if (!dst) {
            pw_stream_queue_buffer(d->playback, b);
            return;
        }
        const int ch = std::max(1, d->txChannels);
        uint32_t n = buf->datas[0].maxsize / sizeof(float) / static_cast<uint32_t>(ch);
#if PW_CHECK_VERSION(0, 3, 49)
        if (b->requested > 0)
            n = std::min<uint32_t>(n, static_cast<uint32_t>(b->requested));
#else
        n = std::min<uint32_t>(n, 1024);   // older PipeWire does not say how much it wants
#endif
        self->renderPlayback(dst, n, ch);
        buf->datas[0].chunk->offset = 0;
        buf->datas[0].chunk->stride = static_cast<int32_t>(sizeof(float) * ch);
        buf->datas[0].chunk->size = n * sizeof(float) * static_cast<uint32_t>(ch);
        pw_stream_queue_buffer(d->playback, b);
    }
};

static const pw_registry_events kRegistryEvents = [] {
    pw_registry_events e{};
    e.version = PW_VERSION_REGISTRY_EVENTS;
    e.global = PipeWireCallbacks::registryGlobal;
    e.global_remove = PipeWireCallbacks::registryRemove;
    return e;
}();

static const pw_core_events kCoreEvents = [] {
    pw_core_events e{};
    e.version = PW_VERSION_CORE_EVENTS;
    e.error = PipeWireCallbacks::coreError;
    return e;
}();

static const pw_stream_events kCaptureEvents = [] {
    pw_stream_events e{};
    e.version = PW_VERSION_STREAM_EVENTS;
    e.process = PipeWireCallbacks::captureProcess;
    e.param_changed = PipeWireCallbacks::captureParamChanged;
    return e;
}();

static const pw_stream_events kPlaybackEvents = [] {
    pw_stream_events e{};
    e.version = PW_VERSION_STREAM_EVENTS;
    e.process = PipeWireCallbacks::playbackProcess;
    e.param_changed = PipeWireCallbacks::playbackParamChanged;
    return e;
}();

PipeWireAudio::PipeWireAudio(QObject* parent) : AudioEngine(parent), d_(std::make_unique<Impl>())
{
    pw_init(nullptr, nullptr);
    d_->loop = pw_thread_loop_new("ft8next-audio", nullptr);
    d_->context = pw_context_new(pw_thread_loop_get_loop(d_->loop), nullptr, 0);
    if (!d_->context) {
        error_ = tr("A PipeWire kliens nem indítható (hiányzó PipeWire telepítés?).");
        return;
    }
    pw_thread_loop_lock(d_->loop);
    if (pw_thread_loop_start(d_->loop) == 0)
        d_->core = pw_context_connect(d_->context, nullptr, 0);
    if (d_->core) {
        pw_core_add_listener(d_->core, &d_->coreListener, &kCoreEvents, this);
        d_->registry = pw_core_get_registry(d_->core, PW_VERSION_REGISTRY, 0);
        pw_registry_add_listener(d_->registry, &d_->registryListener, &kRegistryEvents, this);
        connected_ = true;
    } else {
        error_ = tr("Nem sikerült csatlakozni a PipeWire szerverhez. Fut a pipewire szolgáltatás?");
    }
    pw_thread_loop_unlock(d_->loop);
}

PipeWireAudio::~PipeWireAudio()
{
    if (d_->loop)
        pw_thread_loop_stop(d_->loop);
    if (d_->capture)
        pw_stream_destroy(d_->capture);
    if (d_->playback)
        pw_stream_destroy(d_->playback);
    if (d_->metadata)
        pw_proxy_destroy(reinterpret_cast<pw_proxy*>(d_->metadata));
    if (d_->registry)
        pw_proxy_destroy(reinterpret_cast<pw_proxy*>(d_->registry));
    if (d_->core)
        pw_core_disconnect(d_->core);
    if (d_->context)
        pw_context_destroy(d_->context);
    if (d_->loop)
        pw_thread_loop_destroy(d_->loop);
    pw_deinit();
}

QString PipeWireAudio::defaultOutput() const
{
    std::lock_guard<std::mutex> lock(d_->devMutex);
    return d_->defaultSink;
}

QVector<AudioDevice> PipeWireAudio::devices() const
{
    std::lock_guard<std::mutex> lock(d_->devMutex);
    QVector<AudioDevice> out;
    for (const auto& [id, dev] : d_->devices) {
        AudioDevice d = dev;
        if (d.alsaCard < 0) {
            const auto nd = d_->nodeDevice.find(id);
            if (nd != d_->nodeDevice.end()) {
                const auto dc = d_->deviceCard.find(nd->second);
                if (dc != d_->deviceCard.end())
                    d.alsaCard = dc->second;
            }
        }
        out.push_back(d);
    }
    std::sort(out.begin(), out.end(), [](const AudioDevice& a, const AudioDevice& b) { return a.description < b.description; });
    return out;
}

static pw_stream* makeStream(pw_core* core, bool capture, const QString& target, int rate, spa_hook* hook,
                             const pw_stream_events* events, void* data)
{
    pw_properties* props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY,
                                             capture ? "Capture" : "Playback", PW_KEY_MEDIA_ROLE, "Communication",
                                             PW_KEY_NODE_NAME, capture ? "ft8next-rx" : "ft8next-tx",
                                             PW_KEY_APP_NAME, "FT-8 Next", nullptr);
    if (!target.isEmpty())
        pw_properties_set(props, PW_KEY_TARGET_OBJECT, target.toUtf8().constData());
    pw_properties_set(props, PW_KEY_NODE_LATENCY, capture ? "480/12000" : "1024/48000");
    pw_stream* s = pw_stream_new(core, capture ? "FT-8 Next RX" : "FT-8 Next TX", props);
    pw_stream_add_listener(s, hook, events, data);

    uint8_t buffer[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
    spa_audio_info_raw info{};
    info.format = SPA_AUDIO_FORMAT_F32;
    info.rate = static_cast<uint32_t>(rate);
    info.channels = 1;
    info.position[0] = SPA_AUDIO_CHANNEL_MONO;
    const spa_pod* params[1];
    params[0] = spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info);
    const auto flags = static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS |
                                                    PW_STREAM_FLAG_RT_PROCESS);
    pw_stream_connect(s, capture ? PW_DIRECTION_INPUT : PW_DIRECTION_OUTPUT, PW_ID_ANY, flags, params, 1);
    return s;
}

void PipeWireAudio::startCapture(const QString& nodeName)
{
    if (!d_->core)
        return;
    pw_thread_loop_lock(d_->loop);
    if (d_->capture) {
        pw_stream_destroy(d_->capture);
        d_->capture = nullptr;
    }
    resetCaptureClock();
    d_->capture = makeStream(d_->core, true, nodeName, kRxRate, &d_->captureListener, &kCaptureEvents, this);
    pw_thread_loop_unlock(d_->loop);
}

void PipeWireAudio::startPlayback(const QString& nodeName)
{
    if (!d_->core)
        return;
    pw_thread_loop_lock(d_->loop);
    if (d_->playback) {
        pw_stream_destroy(d_->playback);
        d_->playback = nullptr;
    }
    d_->playback = makeStream(d_->core, false, nodeName, kTxRate, &d_->playbackListener, &kPlaybackEvents, this);
    pw_thread_loop_unlock(d_->loop);
}
