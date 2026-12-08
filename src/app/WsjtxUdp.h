// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - WSJT-X compatible UDP messages, so GridTracker2, JTAlert-like
// tools and loggers keep working unchanged.
#pragma once
#include <QDateTime>
#include <QHostAddress>
#include <QObject>
#include <QUdpSocket>

struct UdpStatus {
    quint64 dialFreq = 0;
    QString dxCall, report, myCall, myGrid, dxGrid, txMessage;
    bool txEnabled = false, transmitting = false, decoding = false;
    quint32 rxDf = 0, txDf = 0;
};

class WsjtxUdp : public QObject {
    Q_OBJECT
public:
    explicit WsjtxUdp(QObject* parent = nullptr);
    void setTarget(const QString& host, quint16 port, bool enabled);

    void setMode(const QString& mode) { mode_ = mode; }   // "FT8" or "FT4"
    void sendHeartbeat();
    void sendStatus(const UdpStatus& s);
    void sendDecode(const QTime& time, int snr, double dt, quint32 df, const QString& message);
    void sendClear();
    void sendQsoLogged(const QDateTime& off, const QString& dxCall, const QString& dxGrid, quint64 txFreq,
                       const QString& rstSent, const QString& rstRcvd, const QDateTime& on, const QString& myCall,
                       const QString& myGrid);
    void sendLoggedAdif(const QString& adif);

signals:
    // A client asked us to respond to a decode (WSJT-X "Reply" message).
    void replyRequested(const QString& message, int snr, quint32 df);
    void haltRequested();

private:
    QString mode_ = "FT8";
    QByteArray header(quint32 type) const;
    void send(const QByteArray& data);
    void readPending();

    QUdpSocket socket_;
    QHostAddress host_;
    quint16 port_ = 2237;
    bool enabled_ = false;
};
