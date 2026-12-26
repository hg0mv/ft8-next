// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - web control of the headless program: a small HTTP server on the
// local network. One request per connection, except the event stream.
#pragma once

#include "core/http.hpp"

#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QThreadPool>
#include <QObject>
#include <QVector>

class MainWindow;
class QTcpServer;
#include <QTcpSocket>

class WebServer : public QObject {
    Q_OBJECT
public:
    WebServer(MainWindow* window, const QString& passwordHash, QObject* parent = nullptr);
    bool start(quint16 port);
    QString error() const;

private:
    void accept();
    void read(QTcpSocket* s);
    void handle(QTcpSocket* s, const ft8::HttpRequest& r);
    void login(QTcpSocket* s, const QString& password);
    void loginChecked(const QString& from, bool ok);
    void reply(QTcpSocket* s, int status, const QByteArray& body, const QByteArray& type = "application/json",
               const QByteArray& extra = {});
    void refuse(QTcpSocket* s, int status, const QString& why);
    void startEvents(QTcpSocket* s);
    void send(QTcpSocket* s, const char* event, const QByteArray& data);
    void publish();
    void spectrum(const QByteArray& bins);
    void guard();
    bool loggedIn(const ft8::HttpRequest& r) const;
    QByteArray state() const;

    MainWindow* window_;
    QString passwordHash_;
    QTcpServer* server_;
    QHash<QString, qint64> sessions_;   // token -> expiry (ms)
    struct Failures {
        int count = 0;
        qint64 lastMs = 0;
    };
    QHash<QString, Failures> failures_;   // wrong passwords per address
    QVector<QTcpSocket*> events_;
    QByteArray sent_;          // the state the event streams have
    QElapsedTimer alive_;      // since the last sign of a browser; a clock change cannot stop it
    int recentFailures_ = 0;   // wrong passwords from anyone in the last minute
    qint64 recentSinceMs_ = 0;
    bool hashing_ = false;     // one password check at a time
    QPointer<QTcpSocket> loginSocket_;
    QThreadPool hasher_;       // last member: it is destroyed (and waited for) first
    qint64 pingMs_ = 0;
    int open_ = 0;
};
