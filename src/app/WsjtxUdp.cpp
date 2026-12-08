// SPDX-License-Identifier: GPL-3.0-or-later
#include "WsjtxUdp.h"
#include <QDataStream>
#include <QHostInfo>
#include <QNetworkDatagram>

namespace {
constexpr quint32 kMagic = 0xadbccbda;
constexpr quint32 kSchema = 2;
const QByteArray kId = "FT-8 Next";

void putUtf8(QDataStream& s, const QString& v) { s << v.toUtf8(); }
} // namespace

WsjtxUdp::WsjtxUdp(QObject* parent) : QObject(parent)
{
    socket_.bind(QHostAddress::AnyIPv4, 0);
    connect(&socket_, &QUdpSocket::readyRead, this, &WsjtxUdp::readPending);
}

void WsjtxUdp::setTarget(const QString& host, quint16 port, bool enabled)
{
    host_ = QHostAddress(host);
    if (host_.isNull()) {
        const auto info = QHostInfo::fromName(host);
        if (!info.addresses().isEmpty())
            host_ = info.addresses().first();
    }
    port_ = port;
    enabled_ = enabled && !host_.isNull();
}

QByteArray WsjtxUdp::header(quint32 type) const
{
    QByteArray b;
    QDataStream s(&b, QIODevice::WriteOnly);
    s.setVersion(QDataStream::Qt_5_4);
    s << kMagic << kSchema << type << kId;
    return b;
}

void WsjtxUdp::send(const QByteArray& data)
{
    if (enabled_)
        socket_.writeDatagram(data, host_, port_);
}

void WsjtxUdp::sendHeartbeat()
{
    QByteArray b = header(0);
    QDataStream s(&b, QIODevice::Append);
    s.setVersion(QDataStream::Qt_5_4);
    s << quint32(3) << QByteArray(FT8NEXT_VERSION) << QByteArray("");
    send(b);
}

void WsjtxUdp::sendStatus(const UdpStatus& st)
{
    QByteArray b = header(1);
    QDataStream s(&b, QIODevice::Append);
    s.setVersion(QDataStream::Qt_5_4);
    s << st.dialFreq;
    putUtf8(s, mode_);
    putUtf8(s, st.dxCall);
    putUtf8(s, st.report);
    putUtf8(s, mode_);
    s << st.txEnabled << st.transmitting << st.decoding << st.rxDf << st.txDf;
    putUtf8(s, st.myCall);
    putUtf8(s, st.myGrid);
    putUtf8(s, st.dxGrid);
    s << false;            // tx watchdog
    putUtf8(s, "");        // sub-mode
    s << false;            // fast mode
    s << quint8(0);        // special operation mode
    s << quint32(0);       // frequency tolerance
    s << quint32(mode_ == "FT4" ? 7 : 15);   // T/R period
    putUtf8(s, "Default"); // configuration name
    putUtf8(s, st.txMessage);
    send(b);
}

void WsjtxUdp::sendDecode(const QTime& time, int snr, double dt, quint32 df, const QString& message)
{
    QByteArray b = header(2);
    QDataStream s(&b, QIODevice::Append);
    s.setVersion(QDataStream::Qt_5_4);
    s << true << time << qint32(snr) << dt << df;
    putUtf8(s, mode_ == "FT4" ? "+" : "~");
    putUtf8(s, message);
    s << false << false;
    send(b);
}

void WsjtxUdp::sendClear()
{
    send(header(3));
}

void WsjtxUdp::sendQsoLogged(const QDateTime& off, const QString& dxCall, const QString& dxGrid, quint64 txFreq,
                             const QString& rstSent, const QString& rstRcvd, const QDateTime& on,
                             const QString& myCall, const QString& myGrid)
{
    QByteArray b = header(5);
    QDataStream s(&b, QIODevice::Append);
    s.setVersion(QDataStream::Qt_5_4);
    s << off;
    putUtf8(s, dxCall);
    putUtf8(s, dxGrid);
    s << txFreq;
    putUtf8(s, mode_);
    putUtf8(s, rstSent);
    putUtf8(s, rstRcvd);
    putUtf8(s, "");   // tx power
    putUtf8(s, "");   // comments
    putUtf8(s, "");   // name
    s << on;
    putUtf8(s, "");   // operator
    putUtf8(s, myCall);
    putUtf8(s, myGrid);
    putUtf8(s, "");
    putUtf8(s, "");
    putUtf8(s, "");
    send(b);
}

void WsjtxUdp::sendLoggedAdif(const QString& adif)
{
    QByteArray b = header(12);
    QDataStream s(&b, QIODevice::Append);
    s.setVersion(QDataStream::Qt_5_4);
    putUtf8(s, "<ADIF_VER:5>3.1.4\n<EOH>\n" + adif);
    send(b);
}

void WsjtxUdp::readPending()
{
    while (socket_.hasPendingDatagrams()) {
        const QNetworkDatagram dg = socket_.receiveDatagram();
        QDataStream s(dg.data());
        s.setVersion(QDataStream::Qt_5_4);
        quint32 magic = 0, schema = 0, type = 0;
        QByteArray id;
        s >> magic >> schema >> type >> id;
        if (magic != kMagic)
            continue;
        if (type == 4) {   // Reply
            QTime time;
            qint32 snr = 0;
            double dt = 0;
            quint32 df = 0;
            QByteArray mode, message;
            s >> time >> snr >> dt >> df >> mode >> message;
            emit replyRequested(QString::fromUtf8(message), snr, df);
        } else if (type == 8) {   // Halt Tx
            emit haltRequested();
        }
    }
}
