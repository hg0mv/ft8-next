// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - system clock synchronisation check (systemd-timesyncd / chrony).
#pragma once
#include <QObject>
#include <QProcess>

class TimeSync : public QObject {
    Q_OBJECT
public:
    enum class State { Unknown, Synced, NotSynced };
    explicit TimeSync(QObject* parent = nullptr);
    void check();
    State state() const { return state_; }
    QString detail() const { return detail_; }
    double offsetMs() const { return offsetMs_; }   // NaN if unknown

signals:
    void changed();

private:
    void runChrony();
    State state_ = State::Unknown;
    QString detail_;
    double offsetMs_;
};
