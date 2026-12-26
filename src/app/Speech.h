// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - what a screen reader is told.
#pragma once
#include "DecodeTableModel.h"

#include <QString>
#include <QVector>

namespace speech {

// A decode row as one spoken line: who and what first, then the numbers.
QString rowText(const DecodeRow& r);

struct Announcement {
    QString text;          // empty: nothing to say
    bool urgent = false;   // somebody is calling us
};

// The one short announcement for a receive period: at most three stations, the
// most important first. CQ calls of no special interest only with cqToo.
Announcement slotAnnouncement(const QVector<DecodeRow>& rows, bool cqToo);

} // namespace speech
