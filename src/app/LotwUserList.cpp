// SPDX-License-Identifier: GPL-3.0-or-later
#include "LotwUserList.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
constexpr auto kUrl = "https://lotw.arrl.org/lotw-user-activity.csv";
constexpr int kMaxAgeDays = 7;
// The real list has far more; fewer means an error page or a cut-off file.
constexpr int kMinUsers = 1000;
}

LotwUserList::LotwUserList(QObject* parent) : QObject(parent), net_(new QNetworkAccessManager(this))
{
    path_ = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/lotw-user-activity.csv";
    timer_.setInterval(6 * 3600 * 1000);   // also retries a failed download
    connect(&timer_, &QTimer::timeout, this, &LotwUserList::refresh);
}

void LotwUserList::setEnabled(bool on)
{
    if (on == enabled_)
        return;
    enabled_ = on;
    users_.clear();
    if (on) {
        QFile f(path_);
        if (f.open(QIODevice::ReadOnly))
            parse(f.readAll(), users_);
        timer_.start();
        refresh();
    } else {
        timer_.stop();
    }
    emit changed();
}

int LotwUserList::parse(const QByteArray& csv, ft8::LotwUsers& into) const
{
    // Stations that have not uploaded for a year rarely confirm.
    const QString cutoff = QDateTime::currentDateTimeUtc().date().addDays(-365).toString(Qt::ISODate);
    return into.load(std::string_view(csv.constData(), csv.size()), cutoff.toStdString());
}

void LotwUserList::refresh()
{
    const QFileInfo info(path_);
    if (!enabled_ || busy_
        || (info.exists() && info.lastModified().daysTo(QDateTime::currentDateTime()) < kMaxAgeDays))
        return;
    busy_ = true;
    QNetworkRequest req{QUrl(kUrl)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QString("FT-8 Next/%1").arg(FT8NEXT_VERSION));
    req.setTransferTimeout(120000);
    QNetworkReply* reply = net_->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        busy_ = false;
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            qWarning().noquote() << "LoTW user list:" << reply->errorString();
            return;
        }
        const QByteArray csv = reply->readAll();
        ft8::LotwUsers fresh;
        const int n = parse(csv, fresh);
        if (n < kMinUsers) {
            qWarning() << "LoTW user list: unexpected content, keeping the old one";
            return;
        }
        QDir().mkpath(QFileInfo(path_).path());
        QSaveFile f(path_);
        if (!f.open(QIODevice::WriteOnly) || f.write(csv) != csv.size() || !f.commit())
            qWarning().noquote() << "LoTW user list: cannot write" << path_;
        if (!enabled_)
            return;
        users_ = std::move(fresh);
        qInfo() << "LoTW user list:" << n << "active users";
        emit changed();
    });
}
