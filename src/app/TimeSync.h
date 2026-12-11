// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - clock check: the system's own sync state (systemd-timesyncd /
// chrony), our own SNTP measurement against an NTP server, and the DT of the
// received signals. FT8 needs the PC clock within about ±0.1 s.
#pragma once
#include "core/timesync.hpp"

#include <QDateTime>
#include <QObject>
#include <QProcess>
#include <QVector>

class QUdpSocket;
class QTimer;

class TimeSync : public QObject {
    Q_OBJECT
public:
    explicit TimeSync(QObject* parent = nullptr);

    // NTP server for our own measurement; empty or !enabled = no network query.
    void setNtpServer(const QString& host, bool enabled);
    // Re-reads the system state and measures against the NTP server.
    void check();
    // DT of every decode of one receive slot (live audio only).
    void addSlot(qint64 slotStartMs, const std::vector<float>& dts);
    void clearDt();

    ft8::ClockVerdict verdict() const { return verdict_; }
    const ft8::ClockInputs& inputs() const { return in_; }
    QString ntpServer() const { return ntpEnabled_ ? ntpHost_ : QString(); }
    bool ntpRunning() const { return ntpSocket_ != nullptr; }
    QDateTime ntpTime() const { return ntpTime_; }
    double ntpDelayMs() const { return ntpDelayMs_; }
    int ntpStratum() const { return ntpStratum_; }
    QString ntpError() const { return ntpError_; }

    struct SlotDt {
        qint64 slotMs;
        float median;
        int count;
    };
    const QVector<SlotDt>& slotHistory() const { return history_; }

    // One-line, translated summary for tooltips and the status bar.
    QString summary() const;
    static QString formatMs(double ms);

signals:
    void changed();

private:
    void runTimedatectl();
    void runChrony();
    void startNtp();
    void readNtp();
    void finishNtp();
    void update();

    ft8::ClockInputs in_;
    ft8::ClockVerdict verdict_;
    QString ntpHost_ = "pool.ntp.org";
    bool ntpEnabled_ = true;
    QUdpSocket* ntpSocket_ = nullptr;
    QTimer* ntpSendTimer_ = nullptr;
    std::vector<ft8::UnixUs> ntpSent_;
    std::vector<ft8::SntpSample> ntpSamples_;
    QDateTime ntpTime_;
    double ntpDelayMs_ = 0;
    int ntpStratum_ = 0;
    QString ntpError_;
    std::vector<std::pair<qint64, float>> dts_;   // (slot, DT) of recent decodes
    QVector<SlotDt> history_;
};
