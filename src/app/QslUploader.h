// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - uploads each logged QSO to LoTW (through the TQSL program) and
// to the QRZ.com logbook. QSOs that cannot go out right now (no network,
// server trouble) wait in files in the data folder and are retried.
#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <functional>

class QNetworkAccessManager;
class QProcess;

struct QslSettings {
    bool lotwEnabled = false;
    QString tqslPath = "tqsl";
    QString lotwLocation;      // TQSL station location
    bool qrzEnabled = false;
    QString qrzKey;            // QRZ logbook API key
    bool wavelogEnabled = false;
    QString wavelogUrl;
    QString wavelogKey;        // Wavelog API key, read and write
    QString wavelogStation;    // station_profile_id
    QString wavelogStationName;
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

    struct Station {
        QString id, name;
    };
    // The stations of a Wavelog account; 'error' is empty on success. 'done' is not
    // called once 'context' is gone.
    static void fetchStations(QObject* context, const QString& url, const QString& key,
                              std::function<void(const QList<Station>&, const QString& error)> done);

signals:
    void statusChanged(const QString& text, bool error);

private:
    void flushLotw();
    void flushQrz();
    void flushWavelog();
    QString queuePath(const char* name) const;
    QStringList readQueue(const char* name) const;
    void writeQueue(const char* name, const QStringList& records) const;
    void appendQueue(const char* name, const QStringList& records) const;

    QslSettings s_;
    QNetworkAccessManager* net_ = nullptr;
    QProcess* tqsl_ = nullptr;
    QStringList lotwInFlight_;
    bool qrzBusy_ = false;
    bool wavelogBusy_ = false;
    int wavelogSettings_ = 0;       // bumped when the Wavelog settings change
    int wavelogServerErrors_ = 0;   // 5xx answers in a row
    QTimer retry_;
};
