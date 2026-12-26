// SPDX-License-Identifier: GPL-3.0-or-later
#include "QslUploader.h"
#include "core/qsl.hpp"

#include <algorithm>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTextStream>
#include <QUrlQuery>

namespace {
constexpr const char* kLotwQueue = "lotw_pending.adi";
constexpr const char* kQrzQueue = "qrz_pending.adi";
constexpr const char* kWavelogQueue = "wavelog_pending.adi";
constexpr const char* kFailedQueue = "upload_failed.adi";
constexpr int kRetryMs = 10 * 60 * 1000;
} // namespace

namespace {
// Core outcome text is a translation key; the detail stays as it came.
QString describe(const ft8::UploadOutcome& o)
{
    QString t = QCoreApplication::translate("ft8", o.text.c_str());
    if (!o.detail.empty())
        t += " (" + QString::fromStdString(o.detail) + ")";
    return t;
}
} // namespace

QslUploader::QslUploader(QObject* parent) : QObject(parent), net_(new QNetworkAccessManager(this))
{
    retry_.setSingleShot(true);
    connect(&retry_, &QTimer::timeout, this, [this] {
        flushLotw();
        flushQrz();
        flushWavelog();
    });
}

void QslUploader::configure(const QslSettings& s)
{
    if (s.wavelogUrl != s_.wavelogUrl || s.wavelogKey != s_.wavelogKey || s.wavelogStation != s_.wavelogStation)
        ++wavelogSettings_;
    s_ = s;
    // Anything left from an earlier run goes out now.
    flushLotw();
    flushQrz();
    flushWavelog();
}

QString QslUploader::queuePath(const char* name) const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + "/" + name;
}

QStringList QslUploader::readQueue(const char* name) const
{
    QFile f(queuePath(name));
    QStringList out;
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return out;
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.endsWith("<EOR>", Qt::CaseInsensitive))
            out << line;
    }
    return out;
}

void QslUploader::writeQueue(const char* name, const QStringList& records) const
{
    QFile f(queuePath(name));
    if (records.isEmpty()) {
        f.remove();
        return;
    }
    if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        QTextStream out(&f);
        for (const QString& r : records)
            out << r << "\n";
    }
}

void QslUploader::appendQueue(const char* name, const QStringList& records) const
{
    if (records.isEmpty())
        return;
    QFile f(queuePath(name));
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream out(&f);
        for (const QString& r : records)
            out << r << "\n";
    }
}

void QslUploader::submit(const QString& rec)
{
    if (s_.lotwEnabled) {
        appendQueue(kLotwQueue, {rec});
        flushLotw();
    }
    if (s_.qrzEnabled && !s_.qrzKey.isEmpty()) {
        appendQueue(kQrzQueue, {rec});
        flushQrz();
    }
    if (s_.wavelogEnabled) {
        appendQueue(kWavelogQueue, {rec});
        flushWavelog();
    }
}

// "tqsl" is on the PATH on Linux; on Windows the installer does not add it there.
static QString resolveTqsl(const QString& setting)
{
#ifdef Q_OS_WIN
    if (setting == "tqsl" && QStandardPaths::findExecutable("tqsl").isEmpty()) {
        for (const QString& env : {QStringLiteral("ProgramFiles(x86)"), QStringLiteral("ProgramFiles")}) {
            const QString p = QDir(qEnvironmentVariable(env.toUtf8().constData())).filePath("TrustedQSL/tqsl.exe");
            if (!qEnvironmentVariableIsEmpty(env.toUtf8().constData()) && QFileInfo::exists(p))
                return p;
        }
    }
#endif
    return setting;
}

QStringList QslUploader::tqslLocations()
{
#ifdef Q_OS_WIN
    QFile f(QDir(qEnvironmentVariable("APPDATA")).filePath("TrustedQSL/station_data"));
#else
    QFile f(QDir::home().filePath(".tqsl/station_data"));
#endif
    QStringList out;
    if (!f.open(QIODevice::ReadOnly))
        return out;
    const QByteArray x = f.readAll();
    for (const auto& n : ft8::parseStationLocations(std::string_view(x.constData(), x.size())))
        out << QString::fromStdString(n);
    return out;
}

void QslUploader::flushLotw()
{
    if (!s_.lotwEnabled || tqsl_)
        return;
    const QStringList pending = readQueue(kLotwQueue);
    if (pending.isEmpty())
        return;
    if (s_.lotwLocation.isEmpty()) {
        emit statusChanged(tr("LoTW: nincs kiválasztva TQSL állomáshely a beállításokban"), true);
        return;
    }
    // Sign and upload everything waiting in one TQSL run.
    auto* file = new QTemporaryFile(QDir::tempPath() + "/ft8next-lotw-XXXXXX.adi", this);
    if (!file->open()) {
        delete file;
        return;
    }
    {
        QTextStream out(file);
        out << "FT-8 Next LoTW upload\n<ADIF_VER:5>3.1.4 <PROGRAMID:9>FT-8 Next <EOH>\n";
        for (const QString& r : pending)
            out << r << "\n";
    }
    file->flush();
    lotwInFlight_ = pending;
    writeQueue(kLotwQueue, {});

    tqsl_ = new QProcess(this);
    tqsl_->setProcessChannelMode(QProcess::MergedChannels);
    const QStringList args{"-d", "-u", "-a", "compliant", "-x", "-l", s_.lotwLocation, file->fileName()};
    connect(tqsl_, &QProcess::finished, this, [this, file](int code, QProcess::ExitStatus st) {
        const QString log = QString::fromLocal8Bit(tqsl_->readAll()).trimmed();
        tqsl_->deleteLater();
        tqsl_ = nullptr;
        file->deleteLater();
        const auto o = st == QProcess::NormalExit ? ft8::tqslOutcome(code)
                                                  : ft8::UploadOutcome{ft8::UploadOutcome::Retry, FT8_TR("LoTW: a TQSL leállt")};
        if (!log.isEmpty())
            qInfo().noquote() << "tqsl:" << log.right(400);
        const int n = lotwInFlight_.size();
        if (o.kind == ft8::UploadOutcome::Retry) {
            appendQueue(kLotwQueue, lotwInFlight_);
            retry_.start(kRetryMs);
        } else if (o.kind == ft8::UploadOutcome::Fail) {
            appendQueue(kFailedQueue, lotwInFlight_);
        }
        lotwInFlight_.clear();
        emit statusChanged(describe(o) + (n > 1 ? tr(" (%1 QSO)").arg(n) : QString()),
                           o.kind == ft8::UploadOutcome::Fail);
        if (o.kind != ft8::UploadOutcome::Retry)
            flushLotw();   // QSOs logged meanwhile
    });
    connect(tqsl_, &QProcess::errorOccurred, this, [this, file](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        tqsl_->deleteLater();
        tqsl_ = nullptr;
        file->deleteLater();
        appendQueue(kLotwQueue, lotwInFlight_);
        lotwInFlight_.clear();
#ifdef Q_OS_WIN
        emit statusChanged(tr("LoTW: a TQSL program nem található (%1). Telepítsd: https://www.arrl.org/tqsl-download")
#else
        emit statusChanged(tr("LoTW: a TQSL program nem található (%1). Telepítsd: sudo apt install trustedqsl")
#endif
                               .arg(s_.tqslPath),
                           true);
    });
    emit statusChanged(tr("LoTW: feltöltés…"), false);
    tqsl_->start(resolveTqsl(s_.tqslPath), args);
}

void QslUploader::flushQrz()
{
    if (!s_.qrzEnabled || s_.qrzKey.isEmpty() || qrzBusy_)
        return;
    QStringList pending = readQueue(kQrzQueue);
    if (pending.isEmpty())
        return;
    const QString rec = pending.first();
    qrzBusy_ = true;

    QUrlQuery q;
    q.addQueryItem("KEY", s_.qrzKey);
    q.addQueryItem("ACTION", "INSERT");
    q.addQueryItem("ADIF", rec);
    QNetworkRequest req(QUrl("https://logbook.qrz.com/api"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    req.setHeader(QNetworkRequest::UserAgentHeader, QString("FT-8 Next/%1").arg(FT8NEXT_VERSION));
    QNetworkReply* reply = net_->post(req, q.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, rec] {
        reply->deleteLater();
        qrzBusy_ = false;
        ft8::UploadOutcome o;
        if (reply->error() != QNetworkReply::NoError) {
            o = {ft8::UploadOutcome::Retry, FT8_TR("QRZ: nincs kapcsolat, később újra próbálom")};
        } else {
            const QByteArray body = reply->readAll();
            o = ft8::qrzOutcome(ft8::parseQrzResponse(std::string_view(body.constData(), body.size())));
        }
        QStringList pending = readQueue(kQrzQueue);
        if (o.kind == ft8::UploadOutcome::Retry) {
            emit statusChanged(describe(o), false);
            retry_.start(kRetryMs);
            return;
        }
        pending.removeOne(rec);
        writeQueue(kQrzQueue, pending);
        if (o.kind == ft8::UploadOutcome::Fail)
            appendQueue(kFailedQueue, {rec});
        emit statusChanged(describe(o), o.kind == ft8::UploadOutcome::Fail);
        if (o.kind != ft8::UploadOutcome::Fail)
            flushQrz();   // next waiting QSO
    });
}

namespace {
// A redirect would take the key somewhere else, or turn the POST into a GET.
QNetworkRequest wavelogRequest(const QString& url)
{
    QNetworkRequest req{QUrl(url)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString("FT-8 Next/%1").arg(FT8NEXT_VERSION));
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(30000);
    return req;
}

ft8::UploadOutcome wavelogAnswer(int http, const QByteArray& body)
{
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    QString message = o.value("reason").toString();
    for (const QJsonValue& m : o.value("messages").toArray())
        message += m.toString();
    return ft8::wavelogOutcome(http, o.value("status").toString().toStdString(),
                               o.contains("adif_count") ? o.value("adif_count").toVariant().toInt() : -1,
                               message.toStdString());
}

// The HTTP status, or 0 if the line failed, even part way through an answer.
int wavelogStatus(QNetworkReply* reply)
{
    if (reply->error() > QNetworkReply::NoError && reply->error() < QNetworkReply::ProxyConnectionRefusedError)
        return 0;
    return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

// Why there was no answer. Never errorString(): it can hold the address with the key.
QString lineFault(QNetworkReply* reply)
{
    switch (reply->error()) {
    case QNetworkReply::HostNotFoundError: return QslUploader::tr("a gép nem található");
    case QNetworkReply::ConnectionRefusedError: return QslUploader::tr("a kapcsolatot elutasították");
    case QNetworkReply::SslHandshakeFailedError: return QslUploader::tr("tanúsítványhiba");
    case QNetworkReply::TimeoutError:
    case QNetworkReply::OperationCanceledError: return QslUploader::tr("időtúllépés");
    default: return {};
    }
}
} // namespace

void QslUploader::flushWavelog()
{
    if (!s_.wavelogEnabled || wavelogBusy_)
        return;
    const QStringList pending = readQueue(kWavelogQueue);
    if (pending.isEmpty())
        return;
    const QString url = QString::fromStdString(ft8::wavelogUrl(s_.wavelogUrl.toStdString(), "qso"));
    if (url.isEmpty() || s_.wavelogKey.isEmpty() || s_.wavelogStation.isEmpty()) {
        emit statusChanged(tr("Wavelog: hiányos beállítás (cím, kulcs és állomás kell)"), true);
        return;
    }
    const QString rec = pending.first();
    wavelogBusy_ = true;
    const QJsonObject body{{"key", s_.wavelogKey},
                           {"station_profile_id", s_.wavelogStation},
                           {"type", "adif"},
                           {"string", rec}};
    QNetworkRequest req = wavelogRequest(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply* reply = net_->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, rec, settings = wavelogSettings_] {
        reply->deleteLater();
        wavelogBusy_ = false;
        const int http = wavelogStatus(reply);
        ft8::UploadOutcome o = wavelogAnswer(http, reply->readAll());
        if (http == 0 && o.detail.empty())
            o.detail = lineFault(reply).toStdString();
        const bool keep = o.kind == ft8::UploadOutcome::Retry || o.kind == ft8::UploadOutcome::Blocked;
        const bool error = o.kind == ft8::UploadOutcome::Fail || o.kind == ft8::UploadOutcome::Blocked;
        // Corrected while this was on its way: its complaint is out of date.
        if (keep && settings != wavelogSettings_) {
            flushWavelog();
            return;
        }
        emit statusChanged(describe(o), error);
        if (http >= 500) {
            // One QSO the server chokes on must not hold up the rest; if everything
            // fails, stop after a few.
            QStringList waiting = readQueue(kWavelogQueue);
            if (waiting.removeOne(rec)) {
                waiting.append(rec);
                writeQueue(kWavelogQueue, waiting);
            }
            if (++wavelogServerErrors_ < std::min<int>(3, waiting.size())) {
                flushWavelog();
            } else {
                wavelogServerErrors_ = 0;
                retry_.start(kRetryMs);
            }
            return;
        }
        wavelogServerErrors_ = 0;
        if (keep) {
            retry_.start(kRetryMs);
            return;
        }
        QStringList pending = readQueue(kWavelogQueue);
        pending.removeOne(rec);
        writeQueue(kWavelogQueue, pending);
        if (o.kind == ft8::UploadOutcome::Fail)
            appendQueue(kFailedQueue, {rec});
        flushWavelog();   // next waiting QSO
    });
}

void QslUploader::fetchStations(QObject* context, const QString& url, const QString& key,
                                std::function<void(const QList<Station>&, const QString& error)> done)
{
    const QString base = QString::fromStdString(ft8::wavelogUrl(url.toStdString(), "station_info"));
    if (base.isEmpty() || key.isEmpty())
        return done({}, tr("Wavelog: hiányos beállítás (cím, kulcs és állomás kell)"));
    auto* net = new QNetworkAccessManager(context);
    QNetworkReply* reply = net->get(wavelogRequest(base + "/" + QString::fromLatin1(QUrl::toPercentEncoding(key))));
    QObject::connect(reply, &QNetworkReply::finished, context, [net, reply, done] {
        net->deleteLater();
        const int http = wavelogStatus(reply);
        if (http == 0) {
            const QString why = lineFault(reply);
            return done({}, tr("Wavelog: nem érhető el") + (why.isEmpty() ? why : " (" + why + ")"));
        }
        const QByteArray body = reply->readAll();
        const QJsonDocument doc = QJsonDocument::fromJson(body);
        if (http != 200 || !doc.isArray())
            return done({}, describe(wavelogAnswer(http, body)));   // never the URL: the key is in it
        QList<Station> stations;
        for (const QJsonValue& v : doc.array()) {
            const QJsonObject o = v.toObject();
            stations.append({o.value("station_id").toVariant().toString(),
                             QStringLiteral("%1 (%2, %3)").arg(o.value("station_profile_name").toString(),
                                                                o.value("station_callsign").toString(),
                                                                o.value("station_gridsquare").toString())});
        }
        done(stations, stations.isEmpty() ? tr("Wavelog: nincs felvett állomás") : QString());
    });
}
