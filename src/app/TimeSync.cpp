// SPDX-License-Identifier: GPL-3.0-or-later
#include "TimeSync.h"
#include <QStandardPaths>
#include <cmath>
#include <limits>

TimeSync::TimeSync(QObject* parent) : QObject(parent), offsetMs_(std::numeric_limits<double>::quiet_NaN()) {}

void TimeSync::check()
{
    const QString tdc = QStandardPaths::findExecutable("timedatectl");
    if (tdc.isEmpty()) {
        runChrony();
        return;
    }
    auto* p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code) {
        const QString out = QString::fromUtf8(p->readAllStandardOutput()).trimmed();
        p->deleteLater();
        if (code == 0 && (out == "yes" || out == "no")) {
            state_ = out == "yes" ? State::Synced : State::NotSynced;
            detail_ = out == "yes" ? tr("Az óra NTP-vel szinkronizált") : tr("Az óra NINCS szinkronizálva!");
            emit changed();
        }
        runChrony();
    });
    p->start(tdc, {"show", "-p", "NTPSynchronized", "--value"});
}

void TimeSync::runChrony()
{
    const QString chronyc = QStandardPaths::findExecutable("chronyc");
    if (chronyc.isEmpty())
        return;
    auto* p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code) {
        // CSV output: field 5 (index 4) is "System time" offset in seconds.
        const QStringList f = QString::fromUtf8(p->readAllStandardOutput()).trimmed().split(',');
        p->deleteLater();
        if (code == 0 && f.size() > 4) {
            bool ok = false;
            const double s = f[4].toDouble(&ok);
            if (ok) {
                offsetMs_ = s * 1000.0;
                if (state_ == State::Unknown)
                    state_ = std::fabs(offsetMs_) < 100 ? State::Synced : State::NotSynced;
                detail_ += tr(" (chrony eltérés: %1 ms)").arg(offsetMs_, 0, 'f', 1);
                emit changed();
            }
        }
    });
    p->start(chronyc, {"-c", "tracking"});
}
