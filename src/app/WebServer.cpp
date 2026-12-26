// SPDX-License-Identifier: GPL-3.0-or-later
#include "WebServer.h"

#include "MainWindow.h"
#include "WebAuth.h"

#include <QDateTime>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

namespace {

constexpr int kMaxConnections = 32;
constexpr int kMaxEventStreams = 8;
constexpr int kMaxSessions = 8;
constexpr qint64 kSessionMs = 30LL * 24 * 3600 * 1000;
// Without a sign of a browser for this long, the transmitter is switched off.
constexpr qint64 kAliveMs = 15000;
constexpr int kFreeAttempts = 5;
constexpr int kFreeAttemptsAll = 30;
constexpr qint64 kLockMs = 60000;
constexpr qint64 kMaxBacklog = 256 * 1024;

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

QByteArray json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

QString cookie(const ft8::HttpRequest& r)
{
    const auto it = r.headers.find("cookie");
    if (it == r.headers.end())
        return {};
    for (const QString& part : QString::fromStdString(it->second).split(';')) {
        const QString p = part.trimmed();
        if (p.startsWith("ft8next="))
            return p.mid(8);
    }
    return {};
}

} // namespace

WebServer::WebServer(MainWindow* window, const QString& passwordHash, QObject* parent)
    : QObject(parent), window_(window), passwordHash_(passwordHash), server_(new QTcpServer(this))
{
    connect(server_, &QTcpServer::newConnection, this, &WebServer::accept);
    connect(window, &MainWindow::spectrumLine, this, &WebServer::spectrum);
    auto* publisher = new QTimer(this);
    connect(publisher, &QTimer::timeout, this, &WebServer::publish);
    publisher->start(250);
    auto* watch = new QTimer(this);
    connect(watch, &QTimer::timeout, this, &WebServer::guard);
    watch->start(1000);
}

bool WebServer::start(quint16 port) { return server_->listen(QHostAddress::Any, port); }

QString WebServer::error() const { return server_->errorString(); }

void WebServer::accept()
{
    while (QTcpSocket* s = server_->nextPendingConnection()) {
        if (!ft8::isLocalAddress(s->peerAddress().toString().toStdString()) || open_ >= kMaxConnections) {
            s->abort();
            s->deleteLater();
            continue;
        }
        ++open_;
        connect(s, &QTcpSocket::disconnected, this, [this, s] {
            --open_;
            events_.removeAll(s);
            s->deleteLater();
        });
        connect(s, &QTcpSocket::readyRead, this, [this, s] { read(s); });
        // A request that does not arrive in time is dropped; event streams stay.
        QTimer::singleShot(10000, s, [this, s] {
            if (!events_.contains(s))
                s->abort();
        });
    }
}

void WebServer::read(QTcpSocket* s)
{
    if (s->property("done").toBool()) {
        s->readAll();
        return;
    }
    QByteArray buffer = s->property("buffer").toByteArray() + s->read(ft8::kHttpMaxHeader + ft8::kHttpMaxBody + 8);
    ft8::HttpRequest r;
    const auto result =
        ft8::parseHttpRequest(std::string_view(buffer.constData(), static_cast<size_t>(buffer.size())), r);
    if (result == ft8::HttpParse::Incomplete) {
        s->setProperty("buffer", buffer);
        return;
    }
    s->setProperty("done", true);
    s->setProperty("buffer", QByteArray());
    if (result == ft8::HttpParse::Bad)
        reply(s, 400, "{}");
    else
        handle(s, r);
}

void WebServer::reply(QTcpSocket* s, int status, const QByteArray& body, const QByteArray& type,
                      const QByteArray& extra)
{
    static const QHash<int, QByteArray> names = {{200, "OK"},           {400, "Bad Request"}, {401, "Unauthorized"},
                                                 {403, "Forbidden"},    {404, "Not Found"},   {429, "Too Many Requests"},
                                                 {503, "Service Unavailable"}};
    s->write("HTTP/1.1 " + QByteArray::number(status) + " " + names.value(status) + "\r\nContent-Type: " + type +
             "\r\nContent-Length: " + QByteArray::number(body.size()) +
             "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
             "X-Frame-Options: DENY\r\nContent-Security-Policy: default-src 'self'; style-src 'unsafe-inline'; "
             "script-src 'unsafe-inline'; frame-ancestors 'none'\r\n" +
             extra + "\r\n" + body);
    s->disconnectFromHost();
}

void WebServer::refuse(QTcpSocket* s, int status, const QString& why)
{
    reply(s, status, json({{"error", why}}));
}

bool WebServer::loggedIn(const ft8::HttpRequest& r) const
{
    const auto it = sessions_.constFind(cookie(r));
    return it != sessions_.constEnd() && it.value() > nowMs();
}

QByteArray WebServer::state() const { return json(window_->webState()); }

void WebServer::handle(QTcpSocket* s, const ft8::HttpRequest& r)
{
    const auto host = r.headers.find("host");
    if (host == r.headers.end() || !ft8::isLocalHostHeader(host->second))
        return reply(s, 403, "{}");
    // A foreign web page cannot set this header without our permission (CORS).
    if (r.method != "GET" && !(r.method == "POST" && r.headers.count("x-ft8next")))
        return reply(s, 403, "{}");

    if (r.method == "GET" && r.path == "/") {
        QFile page(":/web/index.html");
        if (!page.open(QIODevice::ReadOnly))
            return reply(s, 404, "{}");
        return reply(s, 200, page.readAll(), "text/html; charset=utf-8");
    }
    const QJsonObject body = QJsonDocument::fromJson(QByteArray::fromStdString(r.body)).object();

    if (r.method == "POST" && r.path == "/api/login")
        return login(s, body.value("password").toString());
    // The page's words, in the program's language; needed before logging in.
    if (r.method == "GET" && r.path == "/api/strings")
        return reply(s, 200, json({{"password", tr("Jelszó")},
                                   {"login", tr("Belépés")},
                                   {"cq", tr("CQ")},
                                   {"txOn", tr("Adás engedélyezve")},
                                   {"txOff", tr("Adás ki")},
                                   {"halt", tr("Leállítás")},
                                   {"recent", tr("Utolsó QSO-k")},
                                   {"lost", tr("Megszakadt a kapcsolat a programmal.")},
                                   {"failed", tr("Nem sikerült.")},
                                   {"moved", tr("A lista elmozdult: koppints újra.")}}));
    if (!loggedIn(r))
        return reply(s, 401, "{}");

    if (r.method == "GET" && r.path == "/api/state")
        return reply(s, 200, state());
    if (r.method == "GET" && r.path == "/api/events")
        return startEvents(s);
    if (r.method == "POST" && r.path == "/api/alive") {
        alive_.start();
        return reply(s, 200, "{}");
    }
    if (r.method == "POST" && r.path == "/api/command") {
        alive_.start();
        const QString error = window_->webCommand(body.value("name").toString(), body.value("args").toObject());
        if (!error.isEmpty())
            return refuse(s, 400, error);
        return reply(s, 200, "{}");
    }
    reply(s, 404, "{}");
}

// Checking a password is slow on purpose, so it runs away from the thread that
// keys the rig, one at a time, and guessing is limited per address and overall.
void WebServer::login(QTcpSocket* s, const QString& password)
{
    const qint64 now = nowMs();
    for (auto it = failures_.begin(); it != failures_.end();)
        it = now - it.value().lastMs >= kLockMs ? failures_.erase(it) : std::next(it);
    if (now - recentSinceMs_ >= kLockMs) {
        recentSinceMs_ = now;
        recentFailures_ = 0;
    }
    const QString from = s->peerAddress().toString();
    if (failures_.value(from).count >= kFreeAttempts || recentFailures_ >= kFreeAttemptsAll)
        return refuse(s, 429, tr("Túl sok hibás jelszó: várj egy percet."));
    if (hashing_)
        return refuse(s, 429, tr("Épp egy másik belépést ellenőrzök: próbáld újra."));
    hashing_ = true;
    loginSocket_ = s;
    hasher_.start([this, password, stored = passwordHash_, from] {
        const bool ok = webauth::checkPassword(password, stored);
        QMetaObject::invokeMethod(this, [this, from, ok] { loginChecked(from, ok); }, Qt::QueuedConnection);
    });
}

void WebServer::loginChecked(const QString& from, bool ok)
{
    hashing_ = false;
    if (!ok) {
        Failures& f = failures_[from];
        ++f.count;
        f.lastMs = nowMs();
        ++recentFailures_;
    } else {
        failures_.remove(from);
    }
    QTcpSocket* s = loginSocket_;
    if (!s || s->state() != QAbstractSocket::ConnectedState)
        return;
    if (!ok)
        return refuse(s, 401, tr("Hibás jelszó."));
    while (sessions_.size() >= kMaxSessions) {
        auto oldest = sessions_.begin();
        for (auto it = sessions_.begin(); it != sessions_.end(); ++it)
            if (it.value() < oldest.value())
                oldest = it;
        sessions_.erase(oldest);
    }
    const QString token = webauth::randomToken(16);
    sessions_.insert(token, nowMs() + kSessionMs);
    reply(s, 200, "{}", "application/json",
          "Set-Cookie: ft8next=" + token.toLatin1() + "; HttpOnly; SameSite=Strict; Path=/; Max-Age=2592000\r\n");
}

void WebServer::send(QTcpSocket* s, const char* event, const QByteArray& data)
{
    if (s->bytesToWrite() > kMaxBacklog) {   // a reader that stopped reading
        s->abort();
        return;
    }
    s->write(QByteArray("event: ") + event + "\ndata: " + data + "\n\n");
}

void WebServer::startEvents(QTcpSocket* s)
{
    if (events_.size() >= kMaxEventStreams)
        return reply(s, 503, "{}");
    s->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n"
             "X-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n");
    events_.append(s);
    send(s, "state", state());
}

void WebServer::spectrum(const QByteArray& bins)
{
    const QByteArray data = '"' + bins.toBase64() + '"';
    const auto streams = events_;
    for (QTcpSocket* s : streams)
        if (s->bytesToWrite() < kMaxBacklog / 4)   // a slow reader just misses lines
            send(s, "wf", data);
}

void WebServer::publish()
{
    if (events_.isEmpty())
        return;
    const QByteArray now = state();
    const bool changed = now != sent_;
    sent_ = now;
    // The page answers each ping with /api/alive: that is how we know it is there.
    const bool ping = nowMs() - pingMs_ >= 5000;
    if (ping)
        pingMs_ = nowMs();
    const auto streams = events_;   // send() may drop one
    for (QTcpSocket* s : streams) {
        if (changed)
            send(s, "state", now);
        if (ping && s->state() == QAbstractSocket::ConnectedState)
            send(s, "ping", "{}");
    }
}

void WebServer::guard()
{
    // Also while a last over is still going out with TX already switched off.
    if ((window_->txEnabled() || window_->transmitting()) && (!alive_.isValid() || alive_.elapsed() > kAliveMs)) {
        qWarning("%s", qPrintable(tr("Nincs kapcsolódó böngésző: az adás leállt.")));
        window_->webCommand("halt", {});
    }
}
