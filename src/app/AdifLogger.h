// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - ADIF 3 log file (append-only, one record per QSO).
#pragma once
#include <QDateTime>
#include <QString>

struct QsoRecord {
    QString call, grid, rstSent, rstRcvd, myCall, myGrid, comment, contestId;
    // Contest exchange: as sent and received, serial numbers, Field Day class and section.
    QString stx, stxString, srx, srxString, fdClass, arrlSect;
    QString mode = "FT8";   // "FT8" or "FT4"
    QDateTime on, off;
    double freqHz = 0;   // dial + audio TX frequency
};

class AdifLogger {
public:
    AdifLogger();
    QString path() const { return path_; }
    bool append(const QsoRecord& q, QString* adifRecord = nullptr);
    static QString bandFor(double hz);
    // True if the call is already in the log on the given band.
    bool workedBefore(const QString& call, const QString& band) const;

private:
    QString path_;
};
