// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateCheck.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSettings>
#include <QVersionNumber>

namespace update {

namespace {
constexpr qint64 kDayMs = 24 * 3600 * 1000;
const char* const kReleases = "https://github.com/hg0mv/ft8-next/releases/";

QString bare(const QString& tag) { return tag.startsWith('v') ? tag.mid(1) : tag; }
}

bool isNewer(const QString& tag, const QString& current)
{
    const auto latest = QVersionNumber::fromString(bare(tag));
    return !latest.isNull() && latest.normalized() > QVersionNumber::fromString(bare(current)).normalized();
}

Release parseLatest(const QByteArray& json)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    const QString tag = bare(o.value("tag_name").toString());
    const QString url = o.value("html_url").toString();
    if (QVersionNumber::fromString(tag).isNull() || !url.startsWith(kReleases))
        return {};
    return {tag, QUrl(url)};
}

bool due(qint64 lastMs, qint64 nowMs) { return nowMs < lastMs || nowMs - lastMs >= kDayMs || lastMs == 0; }

} // namespace update

UpdateCheck::UpdateCheck(const QString& current, const QUrl& api, QObject* parent)
    : QObject(parent), current_(current), api_(api), net_(new QNetworkAccessManager(this))
{
    timer_.setInterval(3600 * 1000);   // a program left running asks once a day
    connect(&timer_, &QTimer::timeout, this, [this] {
        if (update::due(QSettings().value("update/lastCheck").toLongLong(), QDateTime::currentMSecsSinceEpoch()))
            request();
    });
}

void UpdateCheck::setAutomatic(bool on)
{
    automatic_ = on;
    if (!on) {
        timer_.stop();
        emit cleared();
        return;
    }
    timer_.start();
    tellStored();
    if (update::due(QSettings().value("update/lastCheck").toLongLong(), QDateTime::currentMSecsSinceEpoch()))
        request();
}

void UpdateCheck::checkNow()
{
    asked_ = true;
    request();
}

void UpdateCheck::tellStored()
{
    const QSettings s;
    const QString version = s.value("update/version").toString();
    if (update::isNewer(version, current_))
        emit found(version, s.value("update/url").toUrl(), false);
}

void UpdateCheck::request()
{
    if (busy_)
        return;
    busy_ = true;
    QSettings().setValue("update/lastCheck", QDateTime::currentMSecsSinceEpoch());
    QNetworkRequest req(api_);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString("FT-8 Next/%1").arg(current_));
    req.setTransferTimeout(30000);
    QNetworkReply* reply = net_->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        busy_ = false;
        const bool asked = std::exchange(asked_, false);
        reply->deleteLater();
        // Nothing answered (no network yet): the day's check is not used up.
        if (!reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid())
            QSettings().remove("update/lastCheck");
        const auto r = reply->error() == QNetworkReply::NoError ? update::parseLatest(reply->readAll())
                                                                : update::Release{};
        if (r.version.isEmpty()) {
            const QString why = reply->error() == QNetworkReply::NoError ? tr("váratlan válasz")
                                                                         : reply->errorString();
            qWarning().noquote() << "Update check:" << why;
            if (asked)
                emit failed(why);
            return;
        }
        QSettings s;
        s.setValue("update/version", r.version);
        s.setValue("update/url", r.url);
        if (update::isNewer(r.version, current_)) {
            if (asked || automatic_)   // not if it was switched off meanwhile
                emit found(r.version, r.url, asked);
        } else if (asked)
            emit upToDate();
    });
}
