// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - model for the decode lists (band activity and QSO window).
#pragma once
#include <QAbstractTableModel>
#include <QColor>
#include <QDateTime>
#include <QSortFilterProxyModel>
#include <QVector>

struct DecodeRow {
    QDateTime slotUtc;
    int snr = 0;
    float dt = 0;
    int freq = 0;
    QString text;
    bool isCq = false;
    bool toMe = false;
    bool fromDx = false;
    bool transmitted = false;   // our own TX line
    quint64 id = 0;             // set by the model: names a row to the web control
    bool slotStart = false;     // first row of a new receive period
    int apType = 0;             // >0: a priori decode (see ft8::ApType)
    QString country;            // DXCC entity of the sending station
    int alert = 0;              // ft8::Alert of the sending station
    QString lotwDate;           // last LoTW upload of the sender, empty = not a user
};

class DecodeTableModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { Time, Snr, Dt, Freq, Message, Country, ColumnCount };
    using QAbstractTableModel::QAbstractTableModel;

    int rowCount(const QModelIndex& = {}) const override { return rows_.size(); }
    int columnCount(const QModelIndex& = {}) const override { return ColumnCount; }
    QVariant data(const QModelIndex& idx, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;

    void append(const QVector<DecodeRow>& rows);
    void clear();
    const DecodeRow& row(int r) const { return rows_[r]; }
    // Re-evaluate alerts of the rows already shown (after a QSO is logged).
    template <typename F> void updateAlerts(F alertOf)
    {
        for (int i = 0; i < rows_.size(); ++i) {
            const int a = alertOf(rows_[i]);
            if (a != rows_[i].alert) {
                rows_[i].alert = a;
                emit dataChanged(index(i, Message), index(i, Country));
            }
        }
    }
    // Same for the LoTW mark (after the user list arrives or is switched off).
    template <typename F> void updateLotw(F dateOf)
    {
        for (int i = 0; i < rows_.size(); ++i) {
            const QString d = dateOf(rows_[i]);
            if (d != rows_[i].lotwDate) {
                rows_[i].lotwDate = d;
                emit dataChanged(index(i, Country), index(i, Country));
            }
        }
    }
    // Instead of an ft8::Alert: already worked in the running contest.
    static constexpr int kDupe = -1;
    static QString alertName(int alert);
    static QColor alertColour(int alert);

private:
    QVector<DecodeRow> rows_;
    quint64 lastId_ = 0;
    static constexpr int kMaxRows = 5000;
};

// QSO window: decodes near the RX frequency, plus anything to/from us or the DX.
class QsoFilterModel : public QSortFilterProxyModel {
    Q_OBJECT
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    void setRxFreq(int hz)
    {
        rx_ = hz;
        invalidateFilter();
    }
    void setText(const QString& t)
    {
        text_ = t.trimmed().toUpper();
        invalidateFilter();
    }
    void setQsoMode(bool on) { qsoMode_ = on; }
    // Screen reader mode: one column that reads the whole row, the callsign first.
    void setSpoken(bool on)
    {
        if (on == spoken_)
            return;
        spoken_ = on;
        invalidate();
    }
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

protected:
    bool filterAcceptsRow(int row, const QModelIndex& parent) const override;
    bool filterAcceptsColumn(int column, const QModelIndex&) const override
    {
        return !spoken_ || column == DecodeTableModel::Message;
    }

private:
    int rx_ = 1500;
    QString text_;
    bool qsoMode_ = false;
    bool spoken_ = false;
};
