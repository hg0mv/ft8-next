// SPDX-License-Identifier: GPL-3.0-or-later
#include "DecodeTableModel.h"
#include "Speech.h"
#include "core/worked.hpp"
#include <QBrush>
#include <QColor>
#include <QFont>

QString DecodeTableModel::alertName(int a)
{
    if (a == kDupe)
        return tr("duplikát");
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

QColor DecodeTableModel::alertColour(int a)
{
    if (a == kDupe)
        return QColor(0x80, 0x80, 0x80);
    switch (static_cast<ft8::Alert>(a)) {
    case ft8::Alert::NewDxcc: return QColor(0xff, 0xd1, 0x66);
    case ft8::Alert::NewDxccBand: return QColor(0xff, 0x96, 0x4d);
    case ft8::Alert::NewGrid:
    case ft8::Alert::NewGridBand: return QColor(0x6f, 0xd8, 0xc4);
    case ft8::Alert::NewCall:
    case ft8::Alert::NewCallBand: return QColor(0xa9, 0xb8, 0xff);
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
            const QString name = r.lotwDate.isEmpty() ? r.country : (r.country + QStringLiteral(" ✓")).trimmed();
            return tag.isEmpty() ? name : name + QStringLiteral(" · ") + tag;
        }
        }
    }
    if (role == Qt::TextAlignmentRole)
        return idx.column() >= Message ? int(Qt::AlignLeft | Qt::AlignVCenter) : int(Qt::AlignRight | Qt::AlignVCenter);
    if (role == Qt::BackgroundRole) {
        if (r.transmitted)
            return QBrush(QColor(0x3a, 0x2e, 0x14));
        if (r.toMe)
            return QBrush(QColor(0x45, 0x1e, 0x1a));
        if (r.fromDx)
            return QBrush(QColor(0x1f, 0x2c, 0x33));
        if (r.isCq)
            return QBrush(QColor(0x18, 0x26, 0x1d));
    }
    if (role == Qt::ForegroundRole && r.alert && !r.transmitted && idx.column() >= Message)
        return QBrush(alertColour(r.alert));
    if (role == Qt::FontRole && r.alert && !r.transmitted && idx.column() >= Message
        && r.alert >= int(ft8::Alert::NewDxccBand)) {
        QFont f;
        f.setBold(true);
        return f;
    }
    if (role == Qt::ToolTipRole && idx.column() == Country && !(r.country.isEmpty() && r.lotwDate.isEmpty())) {
        const QString tag = alertName(r.alert);
        const QString base = tag.isEmpty() ? r.country : r.country + " – " + tag;
        if (r.lotwDate.isEmpty())
            return base;
        const QString lotw = tr("LoTW-felhasználó, utolsó feltöltés: %1").arg(r.lotwDate);
        return base.isEmpty() ? lotw : base + "\n" + lotw;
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
    for (auto i = rows_.size() - rows.size(); i < rows_.size(); ++i)
        rows_[i].id = ++lastId_;
    endInsertRows();
}

void DecodeTableModel::clear()
{
    beginResetModel();
    rows_.clear();
    endResetModel();
}

QVariant QsoFilterModel::data(const QModelIndex& index, int role) const
{
    if (spoken_ && role == Qt::DisplayRole && index.isValid()) {
        const auto* m = static_cast<const DecodeTableModel*>(sourceModel());
        return speech::rowText(m->row(mapToSource(index).row()));
    }
    return QSortFilterProxyModel::data(index, role);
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
