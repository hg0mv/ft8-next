// SPDX-License-Identifier: GPL-3.0-or-later
#include "TimeSync.h"

#include <QHostInfo>
#include <QNetworkDatagram>
#include <QStandardPaths>
#include <QTimer>
#include <QUdpSocket>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace {

ft8::UnixUs nowUs()
{
    using namespace std::chrono;
    return duration_cast<microseconds>(system_clock::now().time_since_epoch()).count();
}

constexpr int kNtpRequests = 4;        // pick the one with the shortest round trip
constexpr int kNtpSpacingMs = 250;
constexpr int kNtpTimeoutMs = 3000;
constexpr size_t kMaxDecodes = 200;    // DT statistics over this many recent decodes
constexpr qint64 kMaxDtAgeMs = 30 * 60 * 1000;
constexpr int kMaxHistory = 40;        // slots shown in the DT plot

} // namespace

TimeSync::TimeSync(QObject* parent) : QObject(parent) {}

void TimeSync::setNtpServer(const QString& host, bool enabled)
{
    const QString h = host.trimmed();
    const bool on = enabled && !h.isEmpty();
    if (h == ntpHost_ && on == ntpEnabled_)
        return;
    ntpHost_ = h;
    ntpEnabled_ = on;
    in_.ntpOffsetMs.reset();   // measured against the old server
    ntpError_.clear();
    if (on) {
        QTimer::singleShot(0, this, &TimeSync::startNtp);
    } else {
        in_.ntpOffsetMs.reset();
        ntpTime_ = {};
        ntpError_.clear();
        update();
    }
}

void TimeSync::check()
{
    runTimedatectl();
    runChrony();
    startNtp();
}

void TimeSync::runTimedatectl()
{
    const QString tdc = QStandardPaths::findExecutable("timedatectl");
    if (tdc.isEmpty())
        return;
    auto* p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code) {
        const QString out = QString::fromUtf8(p->readAllStandardOutput()).trimmed();
        p->deleteLater();
        if (code == 0 && (out == "yes" || out == "no")) {
            in_.daemonSynced = out == "yes";
            update();
        }
    });
    connect(p, &QProcess::errorOccurred, p, &QObject::deleteLater);
    p->start(tdc, {"show", "-p", "NTPSynchronized", "--value"});
}

void TimeSync::runChrony()
{
    const QString chronyc = QStandardPaths::findExecutable("chronyc");
    if (chronyc.isEmpty())
        return;
    auto* p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code) {
        // CSV output: field 5 (index 4) is the "System time" correction in
        // seconds, positive when the clock is slow (chrony's client.c prints
        // "slow" for a positive value): the same sign as an NTP offset.
        const QStringList f = QString::fromUtf8(p->readAllStandardOutput()).trimmed().split(',');
        p->deleteLater();
        if (code == 0 && f.size() > 4) {
            bool ok = false;
            const double s = f[4].toDouble(&ok);
            if (ok) {
                in_.daemonOffsetMs = s * 1000.0;
                update();
            }
        }
    });
    connect(p, &QProcess::errorOccurred, p, &QObject::deleteLater);
    p->start(chronyc, {"-c", "tracking"});
}

void TimeSync::startNtp()
{
    if (!ntpEnabled_ || ntpSocket_)
        return;
    const QString host = ntpHost_;
    QHostInfo::lookupHost(host, this, [this, host](const QHostInfo& info) {
        if (ntpSocket_ || host != ntpHost_ || !ntpEnabled_)
            return;
        QHostAddress addr;
        for (const auto& a : info.addresses())
            if (a.protocol() == QAbstractSocket::IPv4Protocol) {
                addr = a;
                break;
            }
        if (addr.isNull() && !info.addresses().isEmpty())
            addr = info.addresses().first();
        if (addr.isNull()) {
            ntpError_ = tr("A(z) %1 szerver nem található").arg(host);
            update();
            return;
        }
        ntpSocket_ = new QUdpSocket(this);
        ntpSent_.clear();
        ntpSamples_.clear();
        connect(ntpSocket_, &QUdpSocket::readyRead, this, &TimeSync::readNtp);
        ntpSendTimer_ = new QTimer(ntpSocket_);
        auto send = [this, addr] {
            if (!ntpSocket_)
                return;
            const ft8::UnixUs t1 = nowUs();
            const auto req = ft8::sntpRequest(t1);
            ntpSent_.push_back(t1);
            ntpSocket_->writeDatagram(reinterpret_cast<const char*>(req.data()), req.size(), addr, 123);
            if (static_cast<int>(ntpSent_.size()) >= kNtpRequests)
                ntpSendTimer_->stop();
        };
        connect(ntpSendTimer_, &QTimer::timeout, this, send);
        ntpSendTimer_->start(kNtpSpacingMs);
        send();
        QTimer::singleShot(kNtpTimeoutMs, ntpSocket_, [this] { finishNtp(); });
    });
}

void TimeSync::readNtp()
{
    while (ntpSocket_ && ntpSocket_->hasPendingDatagrams()) {
        const QNetworkDatagram dg = ntpSocket_->receiveDatagram();
        const ft8::UnixUs t4 = nowUs();
        const QByteArray b = dg.data();
        ft8::SntpSample s;
        for (ft8::UnixUs t1 : ntpSent_) {
            s = ft8::sntpParse(reinterpret_cast<const uint8_t*>(b.constData()), b.size(), t1, t4);
            if (s.ok)
                break;
        }
        if (!s.ok)
            qInfo("NTP: ignored reply from %s: %s", qPrintable(dg.senderAddress().toString()), s.error);
        ntpSamples_.push_back(s);
    }
    int ok = 0;
    for (const auto& s : ntpSamples_)
        ok += s.ok;
    if (ok >= kNtpRequests)
        finishNtp();
}

void TimeSync::finishNtp()
{
    if (!ntpSocket_)
        return;
    const auto best = ft8::bestSntpSample(ntpSamples_);
    if (best) {
        in_.ntpOffsetMs = best->offsetMs;
        ntpDelayMs_ = best->delayMs;
        ntpStratum_ = best->stratum;
        ntpTime_ = QDateTime::currentDateTimeUtc();
        ntpError_.clear();
        qInfo("NTP %s: offset %+.1f ms, delay %.1f ms, stratum %d", qPrintable(ntpHost_), best->offsetMs,
              best->delayMs, best->stratum);
    } else {
        // Keep an older measurement: one lost answer does not make the clock wrong.
        ntpError_ = tr("Nem válaszolt: %1").arg(ntpHost_);
    }
    ntpSocket_->deleteLater();
    ntpSocket_ = nullptr;
    ntpSendTimer_ = nullptr;
    update();
}

void TimeSync::addSlot(qint64 slotStartMs, const std::vector<float>& dts)
{
    for (float d : dts)
        dts_.emplace_back(slotStartMs, d);
    // Only recent decodes: after a clock fix the old DT values no longer apply.
    dts_.erase(std::remove_if(dts_.begin(), dts_.end(),
                              [&](const auto& x) { return x.first < slotStartMs - kMaxDtAgeMs; }),
               dts_.end());
    if (dts_.size() > kMaxDecodes)
        dts_.erase(dts_.begin(), dts_.end() - kMaxDecodes);
    if (!dts.empty()) {
        const auto st = ft8::dtStats(dts);
        history_.push_back({slotStartMs, static_cast<float>(st.median), st.count});
        if (history_.size() > kMaxHistory)
            history_.remove(0, history_.size() - kMaxHistory);
    }
    std::vector<float> all;
    all.reserve(dts_.size());
    for (const auto& x : dts_)
        all.push_back(x.second);
    in_.dt = ft8::dtStats(all);
    update();
}

void TimeSync::clearDt()
{
    dts_.clear();
    history_.clear();
    in_.dt = {};
    update();
}

void TimeSync::update()
{
    verdict_ = ft8::assessClock(in_);
    emit changed();
}

QString TimeSync::formatMs(double ms)
{
    if (std::fabs(ms) >= 1000)
        return QString::asprintf("%+.2f s", ms / 1000.0);
    return QString::asprintf("%+.0f ms", ms);
}

QString TimeSync::summary() const
{
    using L = ft8::ClockLevel;
    QStringList lines;
    switch (verdict_.level) {
    case L::Unknown: lines << tr("Óra: még nincs mérés"); break;
    case L::Ok: lines << tr("Óra: rendben"); break;
    case L::Warn: lines << tr("Óra: kis eltérés, érdemes ellenőrizni"); break;
    case L::Bad: lines << tr("Óra: ELTÉR, FT8-hoz javítani kell!"); break;
    }
    if (verdict_.clockErrorMs)
        lines << tr("Eltérés: %1").arg(formatMs(*verdict_.clockErrorMs));
    if (in_.daemonSynced && !*in_.daemonSynced)
        lines << tr("A rendszer nem szinkronizálja az órát (NTP ki van kapcsolva?)");
    if (in_.dt.count > 0)
        lines << tr("DT medián: %1 s (%2 dekód)").arg(QString::asprintf("%+.2f", in_.dt.median)).arg(in_.dt.count);
    lines << tr("Kattints a részletekért.");
    return lines.join('\n');
}
