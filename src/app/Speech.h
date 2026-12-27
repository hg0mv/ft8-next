// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - what a screen reader is told.
#pragma once
#include "DecodeTableModel.h"

#include <QHash>
#include <QString>
#include <QVector>

namespace speech {

// A message without the angle brackets of hashed calls: they are not read aloud.
QString plain(const QString& message);

// Reports only that a state has changed.
struct Edge {
    bool on = false;
    bool changed(bool now)
    {
        if (now == on)
            return false;
        on = now;
        return true;
    }
};

// A station that is a new DXCC calls CQ again and again: it is pointed out
// once in a quarter of an hour. Rows addressed to us are never touched.
class AlertMemory {
public:
    QVector<DecodeRow> filter(QVector<DecodeRow> rows, qint64 nowMs);

private:
    QHash<QString, qint64> at_;
};

// A decode row as one spoken line: who and what first, then the numbers.
QString rowText(const DecodeRow& r);

struct Announcement {
    QString text;          // empty: nothing to say
    bool urgent = false;   // somebody is calling us
};

// The one short announcement for a receive period: at most three stations, the
// most important first. CQ calls of no special interest only with cqToo.
Announcement slotAnnouncement(const QVector<DecodeRow>& rows, bool cqToo);

// Whether this Qt can make a screen reader speak on its own (6.8 and newer).
bool canAnnounce();
void announce(QObject* context, const QString& text, bool urgent);

// Keeps a warning that comes back again and again from being repeated.
class Repeats {
public:
    void said(const QString& text, qint64 nowMs) { at_[text] = nowMs; }
    bool fresh(const QString& text, qint64 nowMs) const
    {
        const auto it = at_.constFind(text);
        return it == at_.constEnd() || nowMs - *it >= 60000;
    }

private:
    QHash<QString, qint64> at_;
};

// The state of the station, asked for with a key.
struct Status {
    QString band;
    double dialHz = 0;
    bool transmitting = false, txEnabled = false;
    QString step, next;        // QSO step and next message (may be empty)
    double alc, watts;         // rig meters while transmitting, NaN = unknown
};
QString statusText(const Status& s);

// The screen reader talks into the system's default output: true if that is (or
// with no radio output chosen, will be) where the radio gets its audio.
bool mayReachRadio(const QString& radioOutput, const QString& systemDefault);

} // namespace speech
