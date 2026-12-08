// SPDX-License-Identifier: GPL-3.0-or-later
#include "PskReporter.h"

#include <QDateTime>
#include <QHostInfo>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUdpSocket>

namespace {
constexpr const char* kHost = "report.pskreporter.info";
constexpr int kIntervalMs = 5 * 60 * 1000;   // the service asks for at most one datagram per 5 minutes
constexpr qint64 kRepeatMs = 60 * 60 * 1000; // report the same call on the same band at most hourly
constexpr qint64 kTemplateMs = 60 * 60 * 1000;

int bandOf(quint64 hz) { return static_cast<int>(hz / 1000000); }   // MHz bucket is enough to tell bands apart
} // namespace

PskReporter::PskReporter(QObject* parent) : QObject(parent), socket_(new QUdpSocket(this))
{
    observationId_ = QRandomGenerator::global()->generate();
    // One socket for the whole session: the server keys its template cache on
    // the source address and port.
    socket_->bind(QHostAddress::AnyIPv4, 0);
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, [this] {
        sendNow();
        // Not aligned to the clock, and a little random, as the service asks.
        timer_.start(kIntervalMs + QRandomGenerator::global()->bounded(30000));
    });
}

void PskReporter::configure(bool enabled, const QString& call, const QString& locator, const QString& antenna)
{
    static const QRegularExpression gridRe("^[A-R]{2}[0-9]{2}([A-X]{2})?$", QRegularExpression::CaseInsensitiveOption);
    const bool valid = call.size() >= 3 && gridRe.match(locator).hasMatch();
    enabled_ = enabled && valid;
    rx_.call = call.toUpper().toStdString();
    rx_.locator = locator.toStdString();
    rx_.software = std::string("FT-8 Next ") + FT8NEXT_VERSION;
    rx_.antenna = antenna.trimmed().toStdString();
    if (!enabled_) {
        timer_.stop();
        queue_.clear();
        emit statusChanged(enabled && !valid ? tr("PSK Reporter: hívójel és lokátor kell a Beállításokban")
                                             : QString());
        return;
    }
    if (server_.isNull())
        lookup();
    if (!timer_.isActive())
        timer_.start(60000 + QRandomGenerator::global()->bounded(30000));   // first upload about a minute in
    emit statusChanged(tr("PSK Reporter: bekapcsolva"));
}

void PskReporter::lookup()
{
    // FT8NEXT_PSK_HOST=host:port sends elsewhere, e.g. pskreporter.info:14739,
    // the service's test listener, or a local port while developing.
    const QString over = qEnvironmentVariable("FT8NEXT_PSK_HOST");
    const QString host = over.isEmpty() ? QString(kHost) : over.section(':', 0, 0);
    if (!over.isEmpty() && over.contains(':'))
        port_ = static_cast<quint16>(over.section(':', 1, 1).toUInt());
    QHostInfo::lookupHost(host, this, [this, host](const QHostInfo& info) {
        for (const QHostAddress& a : info.addresses())
            if (a.protocol() == QAbstractSocket::IPv4Protocol) {
                server_ = a;
                return;
            }
        emit statusChanged(tr("PSK Reporter: %1 nem érhető el (%2)").arg(host, info.errorString()));
    });
}

void PskReporter::addSpot(const QString& call, const QString& locator, quint64 frequencyHz, int snr, qint64 utcMs)
{
    if (!enabled_ || call.isEmpty() || call.startsWith('<') || frequencyHz == 0)
        return;
    const QString key = call + '/' + QString::number(bandOf(frequencyHz));
    const auto it = lastReported_.constFind(key);
    if (it != lastReported_.constEnd() && utcMs - *it < kRepeatMs) {
        // Already queued or reported: only fill in a locator learnt later.
        if (!locator.isEmpty())
            for (auto& s : queue_)
                if (s.call == call.toStdString() && s.locator.empty())
                    s.locator = locator.toStdString();
        return;
    }
    lastReported_.insert(key, utcMs);
    ft8::PskSpot s;
    s.call = call.toStdString();
    s.locator = locator.toStdString();
    s.frequencyHz = static_cast<uint32_t>(frequencyHz);
    s.snr = snr;
    s.mode = mode_.toStdString();
    s.timeUtc = static_cast<uint32_t>(utcMs / 1000);
    queue_.push_back(s);
    if (static_cast<int>(queue_.size()) >= ft8::PskReporterPacket::kMaxSpotsPerPacket)
        sendNow();   // a full datagram may go early
}

void PskReporter::flush()
{
    if (enabled_)
        sendNow();
}

void PskReporter::sendNow()
{
    if (!enabled_ || queue_.empty())
        return;
    if (server_.isNull()) {
        lookup();
        return;   // keep the queue for the next round
    }
    const auto now = static_cast<uint32_t>(QDateTime::currentSecsSinceEpoch());
    while (!queue_.empty()) {
        const size_t n = std::min<size_t>(queue_.size(), ft8::PskReporterPacket::kMaxSpotsPerPacket);
        const std::vector<ft8::PskSpot> batch(queue_.begin(), queue_.begin() + static_cast<long>(n));
        // Templates in the first three datagrams, then hourly.
        const bool templates = datagrams_ < 3 || !sinceTemplates_.isValid() || sinceTemplates_.elapsed() > kTemplateMs;
        const auto bytes = ft8::PskReporterPacket::build(rx_, batch, now, sequence_, observationId_, templates);
        const qint64 w = socket_->writeDatagram(reinterpret_cast<const char*>(bytes.data()),
                                                static_cast<qint64>(bytes.size()), server_, port_);
        if (w < 0) {
            emit statusChanged(tr("PSK Reporter: küldési hiba (%1)").arg(socket_->errorString()));
            return;
        }
        if (templates)
            sinceTemplates_.restart();
        ++datagrams_;
        sequence_ += static_cast<quint32>(n);   // counts records, not datagrams
        sent_ += static_cast<int>(n);
        queue_.erase(queue_.begin(), queue_.begin() + static_cast<long>(n));
    }
    // Forget old entries so the table does not grow all day.
    const qint64 cutoff = QDateTime::currentMSecsSinceEpoch() - kRepeatMs;
    for (auto it = lastReported_.begin(); it != lastReported_.end();)
        it = *it < cutoff ? lastReported_.erase(it) : std::next(it);
    emit statusChanged(tr("PSK Reporter: %1 spot feltöltve, utoljára %2 UTC")
                           .arg(sent_)
                           .arg(QDateTime::currentDateTimeUtc().toString("HH:mm")));
}
