// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - uploads received spots to PSK Reporter (pskreporter.info).
#pragma once

#include "core/pskreporter.hpp"

#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QTimer>
#include <QVector>

class QUdpSocket;

class PskReporter : public QObject {
    Q_OBJECT
public:
    explicit PskReporter(QObject* parent = nullptr);

    // Station data; uploading starts once call and locator are valid.
    void configure(bool enabled, const QString& call, const QString& locator, const QString& antenna);
    // Queue one reception. Duplicates (same call and band within an hour) are dropped.
    void setMode(const QString& mode) { mode_ = mode; }   // "FT8" or "FT4"
    void addSpot(const QString& call, const QString& locator, quint64 frequencyHz, int snr, qint64 utcMs);
    // Send what is queued now (e.g. at program exit).
    void flush();

    int sentSpots() const { return sent_; }
    int queuedSpots() const { return queue_.size(); }

signals:
    void statusChanged(const QString& text);

private:
    QString mode_ = "FT8";
    void sendNow();
    void lookup();

    QUdpSocket* socket_;
    QTimer timer_;
    QHostAddress server_;
    quint16 port_ = 4739;
    bool enabled_ = false;
    ft8::PskReceiver rx_;
    std::vector<ft8::PskSpot> queue_;
    QHash<QString, qint64> lastReported_;   // "CALL/band" -> ms
    quint32 sequence_ = 0;
    quint32 observationId_ = 0;
    int datagrams_ = 0;
    QElapsedTimer sinceTemplates_;
    int sent_ = 0;
};
