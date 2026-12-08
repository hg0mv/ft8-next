// SPDX-License-Identifier: GPL-3.0-or-later
#include "DecodeTableModel.h"
#include <QBrush>
#include <QColor>
#include <QFont>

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
        }
    }
    if (role == Qt::TextAlignmentRole)
        return idx.column() == Message ? int(Qt::AlignLeft | Qt::AlignVCenter) : int(Qt::AlignRight | Qt::AlignVCenter);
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
    if (role == Qt::FontRole && r.slotStart) {
        QFont f;
        f.setBold(false);
        return {};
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
