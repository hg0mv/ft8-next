// SPDX-License-Identifier: GPL-3.0-or-later
#include "BandWatch.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

namespace {
constexpr const char* kQueryUrl = "https://retrieve.pskreporter.info/query";
// The service asks for at most one retrieval every five minutes. The two
// queries take turns, so each one is refreshed about every ten minutes.
constexpr qint64 kMinGapMs = 5 * 60 * 1000;
// Pause against a local test server (FT8NEXT_PSK_QUERY_URL).
constexpr qint64 kTestGapMs = 3000;
constexpr qint64 kMaxBackoffMs = 60 * 60 * 1000;

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
qint64 minGap() { return qEnvironmentVariableIsEmpty("FT8NEXT_PSK_QUERY_URL") ? kMinGapMs : kTestGapMs; }
} // namespace

BandWatch::BandWatch(QObject* parent) : QObject(parent), net_(new QNetworkAccessManager(this))
{
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &BandWatch::query);
    // Reports age out of the windows between two queries.
    ageTimer_.setInterval(60 * 1000);
    connect(&ageTimer_, &QTimer::timeout, this, [this] {
        resummarize();
        emit updated();
    });
}

void BandWatch::configure(const QString& call, const QString& locator)
{
    static const QRegularExpression gridRe("^[A-R]{2}[0-9]{2}([A-X]{2})?$", QRegularExpression::CaseInsensitiveOption);
    const QString c = call.trimmed().toUpper();
    const QString g = gridRe.match(locator.trimmed()).hasMatch() ? locator.trimmed() : QString();
    if (c == call_ && g == grid_)
        return;
    if (c != call_)
        heardReports_.clear();
    if (g.left(4).compare(grid_.left(4), Qt::CaseInsensitive) != 0)
        nearReports_.clear();
    call_ = c;
    grid_ = g;
    resummarize();
    emit updated();
    if (enabled_)
        setEnabled(true);   // re-check the station data
}

void BandWatch::setEnabled(bool on)
{
    const bool changed = on != enabled_;
    enabled_ = on;
    if (changed)
        emit updated();
    if (!on) {
        timer_.stop();
        ageTimer_.stop();
        next_ = {};
        setStatus(tr("Sávfigyelő kikapcsolva"));
        return;
    }
    if (call_.size() < 3 || grid_.isEmpty()) {
        timer_.stop();
        next_ = {};
        setStatus(tr("A sávfigyelőhöz hívójel és lokátor kell a Beállításokban"));
        return;
    }
    ageTimer_.start();
    if (!timer_.isActive() && !reply_)
        refreshSoon();
}

void BandWatch::refreshSoon()
{
    if (!enabled_ || reply_ || call_.size() < 3 || grid_.isEmpty())
        return;
    const qint64 wait = lastRequestMs_ ? lastRequestMs_ + minGap() + backoffMs_ - nowMs() : 0;
    schedule(std::max<qint64>(wait, 2000));
}

void BandWatch::schedule(qint64 delayMs)
{
    timer_.start(static_cast<int>(delayMs));
    next_ = QDateTime::currentDateTimeUtc().addMSecs(delayMs);
}

void BandWatch::query()
{
    if (!enabled_ || reply_)
        return;
    const Kind kind = nextKind_;
    nextKind_ = kind == Kind::HeardMe ? Kind::NearMe : Kind::HeardMe;

    // FT8NEXT_PSK_QUERY_URL points elsewhere, e.g. a local test server.
    const QString over = qEnvironmentVariable("FT8NEXT_PSK_QUERY_URL");
    QUrl url(over.isEmpty() ? QString(kQueryUrl) : over);
    QUrlQuery q;
    if (kind == Kind::HeardMe) {
        // Everyone who reported my signal.
        q.addQueryItem("senderCallsign", call_);
        q.addQueryItem("flowStartSeconds", QString::number(-kHeardMeMinutes * 60));
    } else {
        // What the receivers in my grid square hear: the bands open towards me.
        q.addQueryItem("receiverCallsign", grid_.left(4).toUpper());
        q.addQueryItem("modify", "grid");
        q.addQueryItem("mode", "FT8");
        q.addQueryItem("flowStartSeconds", QString::number(-kNearMeMinutes * 60));
    }
    q.addQueryItem("rronly", "1");
    q.addQueryItem("noactive", "1");
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString("FT-8 Next/%1").arg(FT8NEXT_VERSION));
    req.setTransferTimeout(60000);
    // Qt asks for gzip and unpacks it, as the service prefers.
    lastRequestMs_ = nowMs();
    next_ = {};
    setStatus(kind == Kind::HeardMe ? tr("PSK Reporter lekérdezése: ki hall engem…")
                                    : tr("PSK Reporter lekérdezése: mit hallanak a környéken…"));
    reply_ = net_->get(req);
    connect(reply_, &QNetworkReply::finished, this, [this, kind, r = reply_] { finished(kind, r); });
}

void BandWatch::finished(Kind kind, QNetworkReply* reply)
{
    reply->deleteLater();
    if (reply == reply_)
        reply_ = nullptr;
    const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    QString error;
    if (reply->error() != QNetworkReply::NoError)
        error = http ? QString("HTTP %1").arg(http) : reply->errorString();
    ft8::PskQueryResult res;
    if (error.isEmpty()) {
        res = ft8::parsePskQuery(body.toStdString());
        if (!res.ok)
            error = QString::fromStdString(res.error).simplified().left(120);
    }
    if (!error.isEmpty()) {
        // Back off: double the pause after each failure, up to an hour.
        backoffMs_ = std::clamp<qint64>(backoffMs_ * 2, minGap(), kMaxBackoffMs);
        nextKind_ = kind;   // try the same one again
        setStatus(tr("PSK Reporter lekérdezés sikertelen: %1").arg(error));
    } else {
        backoffMs_ = 0;
        const QDateTime t = QDateTime::currentDateTimeUtc();
        if (kind == Kind::HeardMe) {
            heardReports_ = std::move(res.reports);
            heardMeTime_ = t;
        } else {
            nearReports_ = std::move(res.reports);
            nearMeTime_ = t;
        }
        resummarize();
        setStatus(tr("Frissítve %1 UTC").arg(t.toString("HH:mm")));
        emit updated();
    }
    if (enabled_)
        // A little random, so that many programs do not ask at the same moment.
        schedule(minGap() + backoffMs_ + QRandomGenerator::global()->bounded(minGap() == kMinGapMs ? 20000 : 1));
}

void BandWatch::resummarize()
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const std::string home = grid_.toStdString(), self = call_.toStdString();
    heardMe_ = ft8::summarizeBands(heardReports_, ft8::Side::HeardMe, home, self, now, kHeardMeMinutes * 60);
    nearMe_ = ft8::summarizeBands(nearReports_, ft8::Side::NearMe, home, self, now, kNearMeMinutes * 60);
}

ft8::Opening BandWatch::openingOf(const QString& band) const
{
    ft8::Opening best = ft8::Opening::None;
    for (const auto* list : {&heardMe_, &nearMe_})
        for (const auto& a : *list)
            if (QString::fromStdString(a.band) == band && a.opening > best)
                best = a.opening;
    return best;
}

void BandWatch::setStatus(const QString& s)
{
    if (s == status_)
        return;
    status_ = s;
    emit statusChanged(s);
}
