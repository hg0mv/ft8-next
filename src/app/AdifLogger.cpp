// SPDX-License-Identifier: GPL-3.0-or-later
#include "AdifLogger.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTextStream>

namespace {

QString field(const char* name, const QString& value)
{
    if (value.isEmpty())
        return {};
    return QString("<%1:%2>%3 ").arg(name).arg(value.toUtf8().size()).arg(value);
}

} // namespace

AdifLogger::AdifLogger()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    path_ = dir + "/ft8next_log.adi";
}

QString AdifLogger::bandFor(double hz)
{
    const double m = hz / 1e6;
    struct B { double lo, hi; const char* name; };
    static const B bands[] = {{1.8, 2.0, "160m"},   {3.5, 4.0, "80m"},    {5.06, 5.45, "60m"}, {7.0, 7.3, "40m"},
                              {10.1, 10.15, "30m"}, {14.0, 14.35, "20m"}, {18.068, 18.168, "17m"},
                              {21.0, 21.45, "15m"}, {24.89, 24.99, "12m"}, {28.0, 29.7, "10m"},
                              {50.0, 54.0, "6m"},   {70.0, 71.0, "4m"},   {144.0, 148.0, "2m"}};
    for (const auto& b : bands)
        if (m >= b.lo && m <= b.hi)
            return b.name;
    return {};
}

bool AdifLogger::append(const QsoRecord& q, QString* adifRecord)
{
    QFile f(path_);
    const bool isNew = !f.exists();
    if (!f.open(QIODevice::Append | QIODevice::Text))
        return false;
    QTextStream out(&f);
    if (isNew)
        out << "FT-8 Next ADIF log\n<ADIF_VER:5>3.1.4 <PROGRAMID:9>FT-8 Next <EOH>\n";
    QString rec;
    rec += field("CALL", q.call);
    rec += field("GRIDSQUARE", q.grid);
    // ADIF: FT4 is a submode of MFSK.
    if (q.mode == "FT4") {
        rec += field("MODE", "MFSK");
        rec += field("SUBMODE", "FT4");
    } else {
        rec += field("MODE", "FT8");
    }
    rec += field("RST_SENT", q.rstSent);
    rec += field("RST_RCVD", q.rstRcvd);
    rec += field("QSO_DATE", q.on.toUTC().toString("yyyyMMdd"));
    rec += field("TIME_ON", q.on.toUTC().toString("HHmmss"));
    rec += field("QSO_DATE_OFF", q.off.toUTC().toString("yyyyMMdd"));
    rec += field("TIME_OFF", q.off.toUTC().toString("HHmmss"));
    rec += field("BAND", bandFor(q.freqHz));
    rec += field("FREQ", QString::number(q.freqHz / 1e6, 'f', 6));
    rec += field("STATION_CALLSIGN", q.myCall);
    rec += field("MY_GRIDSQUARE", q.myGrid);
    rec += field("COMMENT", q.comment);
    rec += field("CONTEST_ID", q.contestId);
    rec += field("STX", q.stx);
    rec += field("STX_STRING", q.stxString);
    rec += field("SRX", q.srx);
    rec += field("SRX_STRING", q.srxString);
    rec += field("CLASS", q.fdClass);
    rec += field("ARRL_SECT", q.arrlSect);
    rec += "<EOR>";
    out << rec << "\n";
    if (adifRecord)
        *adifRecord = rec;
    return true;
}

bool AdifLogger::workedBefore(const QString& call, const QString& band) const
{
    QFile f(path_);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    const QString needle = field("CALL", call).trimmed();
    const QString bandTag = field("BAND", band).trimmed();
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString line = in.readLine();
        if (line.contains(needle) && (band.isEmpty() || line.contains(bandTag)))
            return true;
    }
    return false;
}
