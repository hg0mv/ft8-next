// SPDX-License-Identifier: GPL-3.0-or-later
#include "QslUploader.h"
#include "core/qsl.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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
    });
}

void QslUploader::configure(const QslSettings& s)
{
    s_ = s;
    // Anything left from an earlier run goes out now.
    flushLotw();
    flushQrz();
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
