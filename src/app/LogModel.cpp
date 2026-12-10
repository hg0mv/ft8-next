// SPDX-License-Identifier: GPL-3.0-or-later
#include "LogModel.h"

#include "core/cty.hpp"
#include "core/worked.hpp"

#include <QComboBox>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace {

QString q(const std::string& s)
{
    return QString::fromStdString(s);
}

std::string s(const QString& v)
{
    return v.toStdString();
}

} // namespace

// ---- value normalisers --------------------------------------------------------

namespace logfmt {

QString date(const QString& in, bool* ok)
{
    QString d = in;
    d.remove(QRegularExpression("[^0-9]"));
    *ok = d.size() == 8 && QDate::fromString(d, "yyyyMMdd").isValid();
    return *ok ? d : QString();
}

QString time(const QString& in, bool* ok)
{
    QString t = in;
    t.remove(QRegularExpression("[^0-9]"));
    if (t.size() == 4)
        t += "00";
    *ok = t.size() == 6 && QTime::fromString(t, "HHmmss").isValid();
    return *ok ? t : QString();
}

QString grid(const QString& in, bool* ok)
{
    const QString g = in.trimmed();
    if (g.isEmpty()) {
        *ok = true;
        return {};
    }
    static const QRegularExpression re("^[A-Ra-r]{2}[0-9]{2}([A-Xa-x]{2}([0-9]{2})?)?$");
    *ok = re.match(g).hasMatch();
    if (!*ok)
        return {};
    return g.left(4).toUpper() + g.mid(4).toLower();
}

QString call(const QString& in, bool* ok)
{
    const QString c = in.trimmed().toUpper();
    static const QRegularExpression re("^[A-Z0-9/]{3,}$");
    *ok = re.match(c).hasMatch() && c.contains(QRegularExpression("[0-9]"));
    return *ok ? c : QString();
}

QString freqMHz(const QString& in, bool* ok)
{
    QString t = in.trimmed();
    t.replace(',', '.');
    const double v = t.toDouble(ok);
    *ok = *ok && v > 0.1 && v < 300000;
    return *ok ? QString::number(v, 'f', 6) : QString();
}

const QStringList& bandList()
{
    static const QStringList b{"160m", "80m", "60m", "40m", "30m", "20m", "17m",
                               "15m",  "12m", "10m", "6m",  "4m",  "2m"};
    return b;
}

} // namespace logfmt

// ---- LogModel -----------------------------------------------------------------

LogModel::LogModel(const ft8::CtyDatabase* cty, QObject* parent) : QAbstractTableModel(parent), cty_(cty) {}

int LogModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(log_.qsos.size());
}

int LogModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QString LogModel::countryFor(const ft8::AdifQso& r) const
{
    if (cty_ && !cty_->entities().empty()) {
        if (const auto ci = cty_->lookup(r.get("CALL"))) {
            QString n = q(cty_->entities()[ci->entity].name);
            if (n == "Fed. Rep. of Germany")
                n = "Germany";
            else if (n == "Sov Mil Order of Malta")
                n = "SMOM";
            return n;
        }
    }
    return q(r.get("COUNTRY"));
}

QString LogModel::display(const ft8::AdifQso& r, int column) const
{
    switch (column) {
    case Date: {
        const QString d = q(r.get("QSO_DATE"));
        const QDate dd = QDate::fromString(d, "yyyyMMdd");
        return dd.isValid() ? dd.toString("yyyy-MM-dd") : d;
    }
    case Time: {
        const QString t = q(r.get("TIME_ON"));
        if (t.size() >= 4)
            return t.left(2) + ":" + t.mid(2, 2) + (t.size() >= 6 ? ":" + t.mid(4, 2) : QString());
        return t;
    }
    case Call: return q(r.get("CALL"));
    case Grid: return q(r.get("GRIDSQUARE"));
    case Band: return q(r.get("BAND")).toLower();
    case Freq: {
        bool ok = false;
        const double f = q(r.get("FREQ")).toDouble(&ok);
        return ok ? QString::number(f, 'f', 4) : q(r.get("FREQ"));
    }
    case Mode: return q(r.mode());
    case RstSent: return q(r.get("RST_SENT"));
    case RstRcvd: return q(r.get("RST_RCVD"));
    case Comment: return q(r.get("COMMENT"));
    }
    return {};
}

QVariant LogModel::data(const QModelIndex& idx, int role) const
{
    if (!idx.isValid() || idx.row() >= rowCount())
        return {};
    const auto& r = log_.qsos[static_cast<size_t>(idx.row())];
    const int c = idx.column();
    switch (role) {
    case Qt::DisplayRole:
        return c == Country ? countries_.value(idx.row()) : display(r, c);
    case Qt::EditRole:
        if (c == Freq)
            return q(r.get("FREQ"));
        return c == Country ? countries_.value(idx.row()) : display(r, c);
    case Qt::ToolTipRole:
        if (c == Comment || c == Country)
            return data(idx, Qt::DisplayRole);
        return {};
    case Qt::TextAlignmentRole:
        if (c == Freq || c == RstSent || c == RstRcvd)
            return int(Qt::AlignRight | Qt::AlignVCenter);
        return int(Qt::AlignLeft | Qt::AlignVCenter);
    case SortRole:
        switch (c) {
        case Date:
        case Time: return q(r.startKey());
        case Freq: return q(r.get("FREQ")).toDouble();
        case Band: {
            const int i = logfmt::bandList().indexOf(q(r.get("BAND")).toLower());
            return i < 0 ? 99 : i;
        }
        case RstSent:
        case RstRcvd: {
            bool ok = false;
            const int v = display(r, c).toInt(&ok);
            return ok ? QVariant(v) : QVariant(-999);
        }
        default: return data(idx, Qt::DisplayRole).toString().toUpper();
        }
    }
    return {};
}

QVariant LogModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case Date: return tr("Dátum");
    case Time: return QStringLiteral("UTC");
    case Call: return tr("Hívójel");
    case Grid: return tr("Lokátor");
    case Country: return tr("Ország");
    case Band: return tr("Sáv");
    case Freq: return tr("MHz");
    case Mode: return tr("Mód");
    case RstSent: return tr("Adott");
    case RstRcvd: return tr("Kapott");
    case Comment: return tr("Megjegyzés");
    }
    return {};
}

Qt::ItemFlags LogModel::flags(const QModelIndex& idx) const
{
    if (!idx.isValid())
        return Qt::NoItemFlags;
    Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    if (idx.column() != Country)
        f |= Qt::ItemIsEditable;
    return f;
}

bool LogModel::setData(const QModelIndex& idx, const QVariant& value, int role)
{
    if (!idx.isValid() || role != Qt::EditRole || idx.row() >= rowCount())
        return false;
    auto& r = log_.qsos[static_cast<size_t>(idx.row())];
    const QString v = value.toString().trimmed();
    if (v == data(idx, Qt::EditRole).toString())
        return false;   // unchanged: do not mark the log modified
    bool ok = true;
    int firstCol = idx.column(), lastCol = idx.column();
    switch (idx.column()) {
    case Date: {
        const QString d = logfmt::date(v, &ok);
        if (!ok) {
            emit editRejected(tr("Érvénytelen dátum: „%1” (ÉÉÉÉ-HH-NN)").arg(v));
            return false;
        }
        // Keep the end date in step if it was the same day.
        if (r.get("QSO_DATE_OFF") == r.get("QSO_DATE"))
            r.set("QSO_DATE_OFF", s(d));
        r.set("QSO_DATE", s(d));
        break;
    }
    case Time: {
        const QString t = logfmt::time(v, &ok);
        if (!ok) {
            emit editRejected(tr("Érvénytelen időpont: „%1” (ÓÓ:PP vagy ÓÓ:PP:MM)").arg(v));
            return false;
        }
        r.set("TIME_ON", s(t));
        break;
    }
    case Call: {
        const QString c = logfmt::call(v, &ok);
        if (!ok) {
            emit editRejected(tr("Érvénytelen hívójel: „%1”").arg(v));
            return false;
        }
        r.set("CALL", s(c));
        countries_[idx.row()] = countryFor(r);
        lastCol = Country;
        break;
    }
    case Grid: {
        const QString g = logfmt::grid(v, &ok);
        if (!ok) {
            emit editRejected(tr("Érvénytelen lokátor: „%1” (pl. JN97 vagy JN97ab)").arg(v));
            return false;
        }
        r.set("GRIDSQUARE", s(g));
        break;
    }
    case Band:
        if (!v.isEmpty() && !logfmt::bandList().contains(v.toLower())) {
            emit editRejected(tr("Ismeretlen sáv: „%1”").arg(v));
            return false;
        }
        r.set("BAND", s(v.toLower()));
        break;
    case Freq: {
        if (v.isEmpty()) {
            r.erase("FREQ");
            break;
        }
        const QString f = logfmt::freqMHz(v, &ok);
        if (!ok) {
            emit editRejected(tr("Érvénytelen frekvencia: „%1” (MHz-ben, pl. 14.075)").arg(v));
            return false;
        }
        r.set("FREQ", s(f));
        // The band follows the frequency.
        const std::string band = ft8::bandForMHz(f.toDouble());
        if (!band.empty())
            r.set("BAND", band);
        firstCol = Band;
        break;
    }
    case Mode:
        if (v.isEmpty() || v.contains(' ')) {
            emit editRejected(tr("Érvénytelen mód: „%1”").arg(v));
            return false;
        }
        r.setMode(s(v));
        break;
    case RstSent: r.set("RST_SENT", s(v)); break;
    case RstRcvd: r.set("RST_RCVD", s(v)); break;
    case Comment: r.set("COMMENT", s(v)); break;
    default: return false;
    }
    emit dataChanged(index(idx.row(), firstCol), index(idx.row(), lastCol));
    return true;
}

bool LogModel::removeRows(int row, int count, const QModelIndex& parent)
{
    if (parent.isValid() || row < 0 || count <= 0 || row + count > rowCount())
        return false;
    beginRemoveRows({}, row, row + count - 1);
    log_.qsos.erase(log_.qsos.begin() + row, log_.qsos.begin() + row + count);
    countries_.remove(row, count);
    endRemoveRows();
    return true;
}

void LogModel::setLog(ft8::AdifLog log)
{
    beginResetModel();
    log_ = std::move(log);
    countries_.clear();
    countries_.reserve(static_cast<int>(log_.qsos.size()));
    for (const auto& r : log_.qsos)
        countries_.push_back(countryFor(r));
    endResetModel();
}

void LogModel::appendQsos(const std::vector<ft8::AdifQso>& qsos)
{
    if (qsos.empty())
        return;
    const int first = rowCount();
    beginInsertRows({}, first, first + static_cast<int>(qsos.size()) - 1);
    for (const auto& r : qsos) {
        log_.qsos.push_back(r);
        countries_.push_back(countryFor(r));
    }
    endInsertRows();
}

void LogModel::replaceQso(int row, ft8::AdifQso r)
{
    if (row < 0 || row >= rowCount())
        return;
    countries_[row] = countryFor(r);
    log_.qsos[static_cast<size_t>(row)] = std::move(r);
    emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
}

QDate LogModel::date(int row) const
{
    return QDate::fromString(q(log_.qsos[static_cast<size_t>(row)].get("QSO_DATE")), "yyyyMMdd");
}

QStringList LogModel::bands() const
{
    QSet<QString> seen;
    for (const auto& r : log_.qsos)
        seen.insert(q(r.get("BAND")).toLower());
    seen.remove(QString());
    QStringList out;
    for (const QString& b : logfmt::bandList())
        if (seen.remove(b))
            out << b;
    QStringList rest(seen.begin(), seen.end());
    rest.sort();
    return out + rest;
}

QStringList LogModel::modes() const
{
    QSet<QString> seen;
    for (const auto& r : log_.qsos)
        seen.insert(q(r.mode()).toUpper());
    seen.remove(QString());
    QStringList out(seen.begin(), seen.end());
    out.sort();
    return out;
}

// ---- LogFilterModel -------------------------------------------------------------

void LogFilterModel::setText(const QString& t)
{
    text_ = t.trimmed();
    invalidateFilter();
}

void LogFilterModel::setBand(const QString& b)
{
    band_ = b;
    invalidateFilter();
}

void LogFilterModel::setMode(const QString& m)
{
    mode_ = m;
    invalidateFilter();
}

void LogFilterModel::setSince(const QDate& d)
{
    since_ = d;
    invalidateFilter();
}

bool LogFilterModel::filterAcceptsRow(int row, const QModelIndex& parent) const
{
    auto* m = static_cast<const LogModel*>(sourceModel());
    auto text = [&](int col) { return m->index(row, col, parent).data().toString(); };
    if (!band_.isEmpty() && text(LogModel::Band).compare(band_, Qt::CaseInsensitive) != 0)
        return false;
    if (!mode_.isEmpty() && text(LogModel::Mode).compare(mode_, Qt::CaseInsensitive) != 0)
        return false;
    if (since_.isValid()) {
        const QDate d = m->date(row);
        if (!d.isValid() || d < since_)
            return false;
    }
    if (text_.isEmpty())
        return true;
    for (int col : {LogModel::Call, LogModel::Grid, LogModel::Country, LogModel::Comment})
        if (text(col).contains(text_, Qt::CaseInsensitive))
            return true;
    return false;
}

// ---- LogDelegate ------------------------------------------------------------------

QWidget* LogDelegate::createEditor(QWidget* parent, const QStyleOptionViewItem& opt, const QModelIndex& idx) const
{
    if (idx.column() == LogModel::Band || idx.column() == LogModel::Mode) {
        auto* cb = new QComboBox(parent);
        cb->setEditable(idx.column() == LogModel::Mode);
        if (idx.column() == LogModel::Band)
            cb->addItems(logfmt::bandList());
        else
            cb->addItems({"FT8", "FT4"});
        return cb;
    }
    return QStyledItemDelegate::createEditor(parent, opt, idx);
}

void LogDelegate::setEditorData(QWidget* editor, const QModelIndex& idx) const
{
    if (auto* cb = qobject_cast<QComboBox*>(editor)) {
        const QString v = idx.data(Qt::EditRole).toString();
        const int i = cb->findText(v, Qt::MatchFixedString);
        if (i >= 0)
            cb->setCurrentIndex(i);
        else if (cb->isEditable())
            cb->setEditText(v);
        return;
    }
    QStyledItemDelegate::setEditorData(editor, idx);
}

void LogDelegate::setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& idx) const
{
    if (auto* cb = qobject_cast<QComboBox*>(editor)) {
        model->setData(idx, cb->currentText(), Qt::EditRole);
        return;
    }
    QStyledItemDelegate::setModelData(editor, model, idx);
}
