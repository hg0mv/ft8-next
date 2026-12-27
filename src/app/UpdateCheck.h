// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - tells that a newer release is out. Nothing is downloaded.
#pragma once
#include <QObject>
#include <QTimer>
#include <QUrl>

class QNetworkAccessManager;

namespace update {

struct Release {
    QString version;   // empty: no usable release
    QUrl url;
};

bool isNewer(const QString& tag, const QString& current);
// GitHub's answer for the latest release; only links to our own releases pass.
Release parseLatest(const QByteArray& json);
bool due(qint64 lastMs, qint64 nowMs);   // once a day

} // namespace update

class UpdateCheck : public QObject {
    Q_OBJECT
public:
    UpdateCheck(const QString& current, const QUrl& api, QObject* parent = nullptr);
    void setAutomatic(bool on);
    void checkNow();   // asked for by the user: always answers

signals:
    void found(const QString& version, const QUrl& url, bool asked);
    void upToDate();                       // only when asked
    void failed(const QString& reason);    // only when asked
    void cleared();                        // switched off

private:
    void request();
    void tellStored();

    const QString current_;
    const QUrl api_;
    QNetworkAccessManager* net_;
    QTimer timer_;
    bool automatic_ = false;
    bool busy_ = false;
    bool asked_ = false;
};
