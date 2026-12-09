// SPDX-License-Identifier: GPL-3.0-or-later
#include "DecodeTableModel.h"
#include "core/worked.hpp"
#include <QBrush>
#include <QColor>
#include <QFont>

QString DecodeTableModel::alertName(int a)
{
    switch (static_cast<ft8::Alert>(a)) {
    case ft8::Alert::NewDxcc: return tr("új DXCC");
    case ft8::Alert::NewDxccBand: return tr("új sáv (DXCC)");
    case ft8::Alert::NewGrid: return tr("új lokátor");
    case ft8::Alert::NewGridBand: return tr("új sáv (lokátor)");
    case ft8::Alert::NewCall: return tr("új hívójel");
    case ft8::Alert::NewCallBand: return tr("új a sávon");
    case ft8::Alert::None: break;
    }
    return {};
}

QColor DecodeTableModel::alertColour(int a, bool dark)
{
    switch (static_cast<ft8::Alert>(a)) {
    case ft8::Alert::NewDxcc: return dark ? QColor(0xff, 0x6e, 0xd8) : QColor(0xb0, 0x00, 0x8c);
    case ft8::Alert::NewDxccBand: return dark ? QColor(0xff, 0xa8, 0x4d) : QColor(0xb3, 0x58, 0x00);
    case ft8::Alert::NewGrid:
    case ft8::Alert::NewGridBand: return dark ? QColor(0x55, 0xd6, 0xe6) : QColor(0x00, 0x75, 0x88);
    case ft8::Alert::NewCall:
    case ft8::Alert::NewCallBand: return dark ? QColor(0xa9, 0xb8, 0xff) : QColor(0x34, 0x4f, 0xc4);
    case ft8::Alert::None: break;
    }
    return {};
}

QVariant DecodeTableModel::data(const QModelIndex& idx, int role) const
{
    if (!idx.isValid() || idx.row() >= rows_.size())
        return {};
    const DecodeRow& r = rows_[idx.row()];
    if (role == Qt::DisplayRole) {
        switch (idx.column()) {
        case Time: return r.slotUtc.toString("HHmmss");
        case Snr: return r.transmitted ? QString("TX") : QString::asprintf("%+d", r.snr);
        case Dt: return r.transmitted ? QString() : QString::asprintf("%.1f", r.dt);
        case Freq: return r.freq;
        case Message: return r.apType ? r.text + QStringLiteral("  AP") : r.text;
        case Country: {
            const QString tag = alertName(r.alert);
            return tag.isEmpty() ? r.country : r.country + QStringLiteral(" · ") + tag;
        }
        }
    }
    if (role == Qt::TextAlignmentRole)
        return idx.column() >= Message ? int(Qt::AlignLeft | Qt::AlignVCenter) : int(Qt::AlignRight | Qt::AlignVCenter);
    if (role == Qt::BackgroundRole) {
        if (r.transmitted)
            return QBrush(dark_ ? QColor(0x4a, 0x3c, 0x18) : QColor(0xfb, 0xee, 0xc8));
        if (r.toMe)
            return QBrush(dark_ ? QColor(0x5a, 0x24, 0x2b) : QColor(0xfb, 0xd5, 0xd8));
        if (r.fromDx)
            return QBrush(dark_ ? QColor(0x22, 0x37, 0x5e) : QColor(0xd6, 0xe4, 0xfb));
        if (r.isCq)
            return QBrush(dark_ ? QColor(0x1b, 0x3a, 0x29) : QColor(0xdc, 0xf3, 0xe3));
    }
    if (role == Qt::ForegroundRole && r.alert && !r.transmitted && idx.column() >= Message)
        return QBrush(alertColour(r.alert, dark_));
    if (role == Qt::FontRole && r.alert && !r.transmitted && idx.column() >= Message
        && r.alert >= int(ft8::Alert::NewDxccBand)) {
        QFont f;
        f.setBold(true);
        return f;
    }
    if (role == Qt::ToolTipRole && idx.column() == Country && !r.country.isEmpty()) {
        const QString tag = alertName(r.alert);
        return tag.isEmpty() ? r.country : r.country + " – " + tag;
    }
    if (role == Qt::ToolTipRole && idx.column() == Message) {
        const QString base = tr("Dupla kattintás: hívás / válasz erre az üzenetre");
        if (!r.apType)
            return base;
        return base + "\n" + tr("AP dekód: a gyenge jelet a várt üzenetrész (CQ, saját vagy partner hívójel) előzetes "
                                 "feltételezésével fejtette vissza. Ritkán téves lehet.");
    }
    return {};
}

QVariant DecodeTableModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case Time: return tr("UTC");
    case Snr: return tr("dB");
    case Dt: return tr("DT");
    case Freq: return tr("Hz");
    case Message: return tr("Üzenet");
    case Country: return tr("Ország");
    }
    return {};
}

void DecodeTableModel::append(const QVector<DecodeRow>& rows)
{
    if (rows.isEmpty())
        return;
    if (rows_.size() + rows.size() > kMaxRows) {
        const int drop = rows_.size() + rows.size() - kMaxRows;
        beginRemoveRows({}, 0, drop - 1);
        rows_.remove(0, drop);
        endRemoveRows();
    }
    beginInsertRows({}, rows_.size(), rows_.size() + rows.size() - 1);
    rows_ += rows;
    endInsertRows();
}

void DecodeTableModel::clear()
{
    beginResetModel();
    rows_.clear();
    endResetModel();
}

bool QsoFilterModel::filterAcceptsRow(int row, const QModelIndex& parent) const
{
    auto* m = static_cast<DecodeTableModel*>(sourceModel());
    const DecodeRow& r = m->row(row);
    if (!text_.isEmpty() && !r.text.contains(text_))
        return false;
    if (!qsoMode_)
        return true;
    Q_UNUSED(parent)
    return r.transmitted || r.toMe || r.fromDx || std::abs(r.freq - rx_) <= 20;
}
