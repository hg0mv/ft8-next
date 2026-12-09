// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - uploads each logged QSO to LoTW (through the TQSL program) and
// to the QRZ.com logbook. QSOs that cannot go out right now (no network,
// server trouble) wait in files in the data folder and are retried.
#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

class QNetworkAccessManager;
class QProcess;

struct QslSettings {
    bool lotwEnabled = false;
    QString tqslPath = "tqsl";
    QString lotwLocation;      // TQSL station location
    bool qrzEnabled = false;
    QString qrzKey;            // QRZ logbook API key
};

class QslUploader : public QObject {
    Q_OBJECT
public:
    explicit QslUploader(QObject* parent = nullptr);
    void configure(const QslSettings& s);
    // One ADIF record ("<CALL:..>...<EOR>") of a QSO just logged.
    void submit(const QString& adifRecord);
    // Station locations defined in TQSL (~/.tqsl/station_data).
    static QStringList tqslLocations();

signals:
    void statusChanged(const QString& text, bool error);

private:
    void flushLotw();
    void flushQrz();
    QString queuePath(const char* name) const;
    QStringList readQueue(const char* name) const;
    void writeQueue(const char* name, const QStringList& records) const;
    void appendQueue(const char* name, const QStringList& records) const;

    QslSettings s_;
    QNetworkAccessManager* net_ = nullptr;
    QProcess* tqsl_ = nullptr;
    QStringList lotwInFlight_;
    bool qrzBusy_ = false;
    QTimer retry_;
};
