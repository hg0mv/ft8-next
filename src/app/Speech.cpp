// SPDX-License-Identifier: GPL-3.0-or-later
#include "Speech.h"

#include "core/cty.hpp"
#include "core/message.hpp"
#include "core/qso.hpp"
#include "core/worked.hpp"

#include <QAccessible>
#include <QCoreApplication>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace speech {
namespace {

QString tr(const char* source) { return QCoreApplication::translate("speech", source); }

// "<KH7Z>" is a hashed call we know, "<...>" one we do not.
QString callName(const std::string& call)
{
    QString c = QString::fromStdString(call);
    if (c == QLatin1String("<...>"))
        return tr("ismeretlen hívójel");
    return c.remove('<').remove('>');
}

// Who is heard and what they say.
QString meaning(const DecodeRow& r)
{
    const auto pm = ft8::parseMessage(r.text.toStdString());
    if (!pm.valid || pm.from.empty()) {
        // Free text, or a message we cannot take apart: no angle brackets aloud.
        QString t = r.text;
        if (t.contains(QLatin1String("<..."))) {
            t.remove(QLatin1String("<...>"));
            t = tr("ismeretlen hívójel") + QStringLiteral(", ") + t.simplified();
        }
        return t.remove('<').remove('>');
    }
    const QString from = callName(pm.from), extra = QString::fromStdString(pm.extra);
    if (pm.cq) {
        const QString mod = QString::fromStdString(pm.cqModifier);
        return from + (mod.isEmpty() ? QStringLiteral(", CQ") : QStringLiteral(", CQ ") + mod);
    }
    if (!pm.rr73To.empty())
        return tr("%1, RR73: %2, %3: %4").arg(from, callName(pm.rr73To), extra, callName(pm.to));
    if (r.toMe) {
        if (extra.isEmpty() || ft8::isGrid4(pm.extra))
            return tr("%1, téged hív").arg(from);
        return tr("%1, neked: %2").arg(from, extra);
    }
    return tr("%1, %2 állomásnak: %3").arg(from, callName(pm.to), extra);
}

QString decibel(const DecodeRow& r) { return tr("%1 decibel").arg(QString::asprintf("%+d", r.snr)); }

// Smaller is more important; -1: not worth interrupting for.
int rank(const DecodeRow& r, bool cqToo)
{
    if (r.transmitted)
        return -1;
    if (r.toMe)
        return 0;
    if (r.fromDx)
        return 1;
    if (r.isCq && r.alert == int(ft8::Alert::NewDxcc))
        return 2;
    if (r.isCq && r.alert == int(ft8::Alert::NewDxccBand))
        return 3;
    return r.isCq && cqToo ? 4 : -1;
}

} // namespace

QString plain(const QString& message)
{
    QString t = message;
    if (t.contains(QLatin1String("<...>")))
        t.replace(QLatin1String("<...>"), tr("ismeretlen hívójel"));
    return t.remove('<').remove('>');
}

QVector<DecodeRow> AlertMemory::filter(QVector<DecodeRow> rows, qint64 nowMs)
{
    for (DecodeRow& r : rows) {
        if (!r.isCq || r.toMe || r.fromDx || r.transmitted ||
            (r.alert != int(ft8::Alert::NewDxcc) && r.alert != int(ft8::Alert::NewDxccBand)))
            continue;
        const QString call = QString::fromStdString(ft8::parseMessage(r.text.toStdString()).from);
        const auto it = at_.constFind(call);
        if (it != at_.constEnd() && nowMs - *it < 15 * 60000)
            r.alert = 0;
        else
            at_[call] = nowMs;
    }
    return rows;
}

QString rowText(const DecodeRow& r)
{
    if (r.transmitted)
        return tr("Adtam: %1").arg(plain(r.text));
    QStringList parts {meaning(r)};
    const QString alert = DecodeTableModel::alertName(r.alert);
    if (!alert.isEmpty())
        parts << alert;
    parts << decibel(r);
    if (!r.country.isEmpty())
        parts << r.country;
    if (r.apType)
        parts << QStringLiteral("AP");
    parts << QStringLiteral("%1 Hz").arg(r.freq);
    return parts.join(QStringLiteral(", "));
}

Announcement slotAnnouncement(const QVector<DecodeRow>& rows, bool cqToo)
{
    QVector<std::pair<int, const DecodeRow*>> picked;
    for (const DecodeRow& r : rows)
        if (const int k = rank(r, cqToo); k >= 0)
            picked.push_back({k, &r});
    std::stable_sort(picked.begin(), picked.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    constexpr int kMax = 3;
    Announcement out;
    QStringList items;
    for (int i = 0; i < picked.size() && i < kMax; ++i) {
        const DecodeRow& r = *picked[i].second;
        QStringList parts {meaning(r)};
        const QString alert = DecodeTableModel::alertName(r.alert);
        if (!alert.isEmpty())
            parts << alert;
        parts << decibel(r);
        if (r.isCq && !r.country.isEmpty())
            parts << r.country;
        items << parts.join(QStringLiteral(", "));
    }
    out.text = items.join(QStringLiteral(". "));
    if (picked.size() > kMax)
        out.text += tr(" és még %1").arg(picked.size() - kMax);
    out.urgent = !picked.isEmpty() && picked.front().first == 0;
    return out;
}

bool canAnnounce() { return QT_VERSION >= QT_VERSION_CHECK(6, 8, 0); }

void announce(QObject* context, const QString& text, bool urgent)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QAccessibleAnnouncementEvent e(context, text);
    e.setPoliteness(urgent ? QAccessible::AnnouncementPoliteness::Assertive
                           : QAccessible::AnnouncementPoliteness::Polite);
    QAccessible::updateAccessibility(&e);
#else
    Q_UNUSED(context) Q_UNUSED(text) Q_UNUSED(urgent)
#endif
}

QString statusText(const Status& s)
{
    QStringList parts {s.band, tr("%1 megahertz").arg(QString::number(s.dialHz / 1e6, 'f', 3)),
                       s.transmitting ? tr("adásban") : tr("vétel")};
    parts << (s.txEnabled ? tr("adás engedélyezve") : tr("adás letiltva")) << s.step;
    if (!s.next.isEmpty())
        parts << tr("következő: %1").arg(plain(s.next));
    if (s.transmitting && !std::isnan(s.alc))
        parts << tr("ALC %1 százalék").arg(std::lround(s.alc * 100));
    if (s.transmitting && !std::isnan(s.watts))
        parts << tr("%1 watt").arg(std::lround(s.watts));
    parts.removeAll(QString());
    return parts.join(QStringLiteral(", "));
}

bool mayReachRadio(const QString& radioOutput, const QString& systemDefault)
{
    return radioOutput.isEmpty() || radioOutput == systemDefault;
}

} // namespace speech
