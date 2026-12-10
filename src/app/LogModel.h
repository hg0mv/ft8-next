// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - table model of the ADIF log for the log window: one row per
// QSO, editable cells, and a filter for search, band, mode and period.
#pragma once

#include "core/adif.hpp"

#include <QAbstractTableModel>
#include <QDate>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QVector>

namespace ft8 {
class CtyDatabase;
}

class LogModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { Date, Time, Call, Grid, Country, Band, Freq, Mode, RstSent, RstRcvd, Comment, ColumnCount };
    static constexpr int SortRole = Qt::UserRole + 1;

    explicit LogModel(const ft8::CtyDatabase* cty, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& idx, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    Qt::ItemFlags flags(const QModelIndex& idx) const override;
    bool setData(const QModelIndex& idx, const QVariant& value, int role) override;
    bool removeRows(int row, int count, const QModelIndex& parent = {}) override;

    void setLog(ft8::AdifLog log);
    const ft8::AdifLog& log() const { return log_; }
    void appendQsos(const std::vector<ft8::AdifQso>& qsos);
    const ft8::AdifQso& qso(int row) const { return log_.qsos[static_cast<size_t>(row)]; }
    void replaceQso(int row, ft8::AdifQso q);
    QString country(int row) const { return countries_.value(row); }
    QDate date(int row) const;

    // Distinct values present, for the filter lists.
    QStringList bands() const;
    QStringList modes() const;

signals:
    // A cell edit was refused; the text says why.
    void editRejected(const QString& why);

private:
    QString countryFor(const ft8::AdifQso& q) const;
    QString display(const ft8::AdifQso& q, int column) const;

    const ft8::CtyDatabase* cty_;
    ft8::AdifLog log_;
    QVector<QString> countries_;
};

class LogFilterModel : public QSortFilterProxyModel {
    Q_OBJECT
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    void setText(const QString& t);
    void setBand(const QString& b);   // empty: all
    void setMode(const QString& m);   // empty: all
    void setSince(const QDate& d);    // invalid: all

protected:
    bool filterAcceptsRow(int row, const QModelIndex& parent) const override;

private:
    QString text_, band_, mode_;
    QDate since_;
};

// Pick lists for the band and mode cells.
class LogDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override;
    void setEditorData(QWidget* editor, const QModelIndex& idx) const override;
    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& idx) const override;
};

namespace logfmt {
// Normalisers for typed-in values; empty optional-like QString() + ok=false when invalid.
QString date(const QString& in, bool* ok);       // -> "YYYYMMDD"
QString time(const QString& in, bool* ok);       // -> "HHMMSS"
QString grid(const QString& in, bool* ok);       // -> "JN97" / "JN97ab", empty allowed
QString call(const QString& in, bool* ok);       // -> upper case, no spaces
QString freqMHz(const QString& in, bool* ok);    // -> "14.075500"
const QStringList& bandList();
} // namespace logfmt
