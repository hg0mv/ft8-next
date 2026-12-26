// SPDX-License-Identifier: GPL-3.0-or-later
#include "LogWindow.h"

#include "Faceplate.h"
#include "LogModel.h"
#include "CabrilloDialog.h"
#include "Theme.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QShortcut>
#include <QTableView>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QFrame* plate(const char* name = "plate")
{
    auto* f = new QFrame;
    f->setObjectName(name);
    return f;
}

QLabel* caption(const QString& t)
{
    auto* l = new QLabel(t);
    l->setObjectName("caption");
    l->setFont(faceplate::captionFont(l->font()));
    return l;
}

} // namespace

LogWindow::LogWindow(const QString& path, const ft8::CtyDatabase* cty, QWidget* parent)
    : QWidget(parent, Qt::Window), path_(path)
{
    setWindowTitle(tr("FT-8 Next – Napló"));
    model_ = new LogModel(cty, this);
    proxy_ = new LogFilterModel(this);
    proxy_->setSourceModel(model_);
    proxy_->setSortRole(LogModel::SortRole);

    // ---- faceplate header: name + file, LCD counters, "modified" lamp
    auto* nameBox = plate();
    auto* nameL = new QVBoxLayout(nameBox);
    nameL->setContentsMargins(16, 8, 16, 8);
    nameL->setSpacing(4);
    nameL->addWidget(caption(tr("ADIF napló")));
    auto* file = new QLabel(QFileInfo(path_).fileName());
    file->setObjectName("fieldLabel");
    file->setToolTip(path_);
    file->setTextInteractionFlags(Qt::TextSelectableByMouse);
    nameL->addWidget(file);

    auto* lcdBox = plate("lcd");
    auto* lcdL = new QHBoxLayout(lcdBox);
    lcdL->setContentsMargins(20, 6, 20, 6);
    lcdL->setSpacing(26);
    const QString lcd = faceplate::lcdFamily();
    auto counter = [&](const QString& name) {
        auto* box = new QVBoxLayout;
        box->setSpacing(0);
        auto* cap = new QLabel(name);
        cap->setObjectName("lcdSmall");
        QFont cf(lcd);
        cf.setPointSizeF(font().pointSizeF() * 0.8);
        cf.setLetterSpacing(QFont::AbsoluteSpacing, 1.2);
        cap->setFont(cf);
        auto* num = new QLabel("0");
        num->setObjectName("nextMsg");   // amber LCD digits
        QFont nf(lcd);
        nf.setPointSizeF(font().pointSizeF() * 1.9);
        num->setFont(nf);
        box->addWidget(cap);
        box->addWidget(num);
        lcdL->addLayout(box);
        return num;
    };
    qsoCount_ = counter(tr("QSO"));
    dxccCount_ = counter(tr("DXCC"));
    bandCount_ = counter(tr("SÁV"));

    auto* lampBox = plate();
    auto* lampL = new QHBoxLayout(lampBox);
    lampL->setContentsMargins(14, 8, 14, 8);
    modLamp_ = new Lamp(tr("Mentetlen"));
    modLamp_->setToolTip(tr("Borostyán: a naplóban mentetlen változás van."));
    lampL->addWidget(modLamp_);

    auto* top = new QHBoxLayout;
    top->setSpacing(10);
    top->addWidget(nameBox);
    top->addWidget(lcdBox);
    top->addWidget(lampBox);
    top->addStretch();

    // ---- filters
    search_ = new QLineEdit;
    search_->setPlaceholderText(tr("Keresés: hívójel, lokátor, ország, megjegyzés"));
    search_->setClearButtonEnabled(true);
    band_ = new QComboBox;
    mode_ = new QComboBox;
    period_ = new QComboBox;
    period_->addItem(tr("Minden idő"), -1);
    period_->addItem(tr("Ma"), 0);
    period_->addItem(tr("Utolsó 7 nap"), 6);
    period_->addItem(tr("Utolsó 30 nap"), 29);
    period_->addItem(tr("Idén"), -2);
    shownLabel_ = new QLabel;
    shownLabel_->setObjectName("fieldLabel");
    auto* filters = new QHBoxLayout;
    filters->addWidget(search_, 1);
    filters->addWidget(band_);
    filters->addWidget(mode_);
    filters->addWidget(period_);
    filters->addWidget(shownLabel_);

    connect(search_, &QLineEdit::textChanged, this, [this](const QString& t) {
        proxy_->setText(t);
        updateStats();
    });
    connect(band_, &QComboBox::currentIndexChanged, this, [this](int) {
        proxy_->setBand(band_->currentData().toString());
        updateStats();
    });
    connect(mode_, &QComboBox::currentIndexChanged, this, [this](int) {
        proxy_->setMode(mode_->currentData().toString());
        updateStats();
    });
    connect(period_, &QComboBox::currentIndexChanged, this, [this](int) {
        const int days = period_->currentData().toInt();
        const QDate today = QDateTime::currentDateTimeUtc().date();
        QDate since;
        if (days >= 0)
            since = today.addDays(-days);
        else if (days == -2)
            since = QDate(today.year(), 1, 1);
        proxy_->setSince(since);
        updateStats();
    });

    // ---- table
    view_ = new QTableView;
    view_->setModel(proxy_);
    view_->setItemDelegate(new LogDelegate(view_));
    view_->setSelectionBehavior(QAbstractItemView::SelectRows);
    view_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    view_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed |
                           QAbstractItemView::SelectedClicked);
    view_->setSortingEnabled(true);
    view_->setWordWrap(false);
    view_->verticalHeader()->hide();
    view_->horizontalHeader()->setHighlightSections(false);
    view_->horizontalHeader()->setStretchLastSection(true);
    view_->setToolTip(tr("Dupla kattintás vagy F2: a cella szerkesztése · Del: törlés · Enter: minden mező"));
    connect(view_->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        const int n = static_cast<int>(selectedSourceRows().size());
        editBtn_->setEnabled(n == 1);
        deleteBtn_->setEnabled(n > 0);
    });

    // ---- buttons
    status_ = new QLabel;
    status_->setProperty("chip", true);
    status_->hide();
    editBtn_ = new QPushButton(tr("Minden mező…"));
    editBtn_->setToolTip(tr("A kijelölt QSO összes ADIF-mezője, a táblázatban nem látszók is."));
    deleteBtn_ = new QPushButton(tr("Törlés"));
    deleteBtn_->setProperty("role", "danger");
    revertBtn_ = new QPushButton(tr("Elvetés"));
    revertBtn_->setToolTip(tr("A mentetlen változások eldobása, a fájl újraolvasása."));
    saveBtn_ = new QPushButton(tr("Mentés"));
    saveBtn_->setProperty("role", "primary");
    saveBtn_->setToolTip(tr("Visszaírás az ADIF fájlba (Ctrl+S). Az első mentés előtt biztonsági másolat készül (.bak)."));
    editBtn_->setEnabled(false);
    deleteBtn_->setEnabled(false);
    auto* cabrillo = new QPushButton(tr("Cabrillo-export…"));
    cabrillo->setToolTip(tr("Versenynapló készítése a beküldéshez."));
    connect(cabrillo, &QPushButton::clicked, this, [this] {
        if (ft8::contestEvents(model_->log()).empty()) {
            QMessageBox::information(this, tr("Cabrillo-export"), tr("A naplóban még nincs versenyben készült QSO."));
            return;
        }
        CabrilloDialog(model_->log(), this).exec();
    });
    connect(editBtn_, &QPushButton::clicked, this, &LogWindow::editSelected);
    connect(deleteBtn_, &QPushButton::clicked, this, &LogWindow::deleteSelected);
    connect(revertBtn_, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Elvetés"), tr("Eldobod a mentetlen változásokat?")) == QMessageBox::Yes)
            revert();
    });
    connect(saveBtn_, &QPushButton::clicked, this, &LogWindow::save);
    auto* bottom = new QHBoxLayout;
    bottom->addWidget(status_);
    bottom->addStretch();
    bottom->addWidget(cabrillo);
    bottom->addSpacing(12);
    bottom->addWidget(editBtn_);
    bottom->addWidget(deleteBtn_);
    bottom->addSpacing(12);
    bottom->addWidget(revertBtn_);
    bottom->addWidget(saveBtn_);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(8);
    lay->addLayout(top);
    lay->addLayout(filters);
    lay->addWidget(view_, 1);
    lay->addLayout(bottom);

    // ---- keys
    auto* del = new QShortcut(QKeySequence::Delete, view_);
    del->setContext(Qt::WidgetShortcut);
    connect(del, &QShortcut::activated, this, &LogWindow::deleteSelected);
    connect(new QShortcut(QKeySequence::Save, this), &QShortcut::activated, this, [this] {
        if (modified_)
            save();
    });
    connect(new QShortcut(QKeySequence::Find, this), &QShortcut::activated, this, [this] {
        search_->setFocus();
        search_->selectAll();
    });
    auto* enter = new QShortcut(QKeySequence(Qt::Key_Return), view_);
    enter->setContext(Qt::WidgetShortcut);
    connect(enter, &QShortcut::activated, this, &LogWindow::editSelected);

    connect(model_, &LogModel::editRejected, this, [this](const QString& why) {
        status_->setText(why);
        setStyleState(status_, "state", "bad");
        status_->show();
        QTimer::singleShot(8000, status_, [this, why] {
            if (status_->text() == why)
                status_->hide();
        });
    });
    connect(model_, &QAbstractItemModel::dataChanged, this, [this] {
        setModified(true);
        updateStats();
    });

    load();
    view_->sortByColumn(LogModel::Date, Qt::DescendingOrder);

    QSettings s;
    resize(1180, 700);
    restoreGeometry(s.value("log/geometry").toByteArray());
    headerRestored_ = view_->horizontalHeader()->restoreState(s.value("log/header").toByteArray());
    if (!headerRestored_)
        view_->resizeColumnsToContents();
}

void LogWindow::setTableFont(const QFont& f)
{
    view_->setFont(f);
    view_->verticalHeader()->setDefaultSectionSize(QFontMetrics(f).height() + 8);
    if (!headerRestored_) {
        view_->resizeColumnsToContents();
        const int pad = QFontMetrics(f).horizontalAdvance("  ");
        const int maxW = QFontMetrics(f).horizontalAdvance(QString(15, 'M'));
        for (int c = 0; c < LogModel::Comment; ++c)
            view_->horizontalHeader()->resizeSection(c, std::min(maxW, view_->horizontalHeader()->sectionSize(c) + pad));
    }
}

std::vector<ft8::AdifQso> LogWindow::newRecordsInFile(bool* readOk)
{
    QFile f(path_);
    *readOk = f.open(QIODevice::ReadOnly);
    if (!*readOk)
        return {};
    const QByteArray data = f.readAll();
    auto log = ft8::parseAdifLog(std::string_view(data.constData(), static_cast<size_t>(data.size())));
    std::vector<ft8::AdifQso> extra;
    // The program only ever appends; anything past what we read is new.
    if (log.qsos.size() > fileCount_)
        extra.assign(log.qsos.begin() + static_cast<long>(fileCount_), log.qsos.end());
    fileCount_ = log.qsos.size();
    return extra;
}

void LogWindow::load()
{
    ft8::AdifLog log;
    QFile f(path_);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray data = f.readAll();
        log = ft8::parseAdifLog(std::string_view(data.constData(), static_cast<size_t>(data.size())));
    }
    fileCount_ = log.qsos.size();
    model_->setLog(std::move(log));
    setModified(false);
    fillFilterLists();
    updateStats();
}

void LogWindow::refreshFromFile()
{
    bool ok = false;
    const auto extra = newRecordsInFile(&ok);
    if (extra.empty())
        return;
    const bool wasModified = modified_;
    model_->appendQsos(extra);
    setModified(wasModified);
    fillFilterLists();
    updateStats();
}

bool LogWindow::save()
{
    // QSOs logged while this window had unsaved edits must not be lost.
    bool readOk = false;
    const auto extra = newRecordsInFile(&readOk);
    model_->appendQsos(extra);

    if (!backedUp_ && QFile::exists(path_)) {
        const QString bak = path_ + ".bak";
        QFile::remove(bak);
        backedUp_ = QFile::copy(path_, bak);
        if (!backedUp_) {
            QMessageBox::warning(this, tr("Mentés"), tr("Nem sikerült biztonsági másolatot készíteni: %1").arg(bak));
            return false;
        }
    }
    QSaveFile f(path_);
    const std::string text = ft8::writeAdifLog(model_->log());
    if (!f.open(QIODevice::WriteOnly) || f.write(text.data(), static_cast<qint64>(text.size())) < 0 || !f.commit()) {
        QMessageBox::warning(this, tr("Mentés"), tr("Nem sikerült írni: %1").arg(path_));
        return false;
    }
    fileCount_ = model_->log().qsos.size();
    setModified(false);
    fillFilterLists();
    updateStats();
    status_->setText(tr("Mentve: %1 QSO").arg(fileCount_));
    setStyleState(status_, "state", "ok");
    status_->show();
    QTimer::singleShot(5000, status_, [this] {
        if (!modified_)
            status_->hide();
    });
    emit logSaved();
    return true;
}

void LogWindow::revert()
{
    load();
    status_->hide();
}

QList<int> LogWindow::selectedSourceRows() const
{
    QList<int> rows;
    for (const QModelIndex& i : view_->selectionModel()->selectedRows())
        rows << proxy_->mapToSource(i).row();
    std::sort(rows.begin(), rows.end());
    return rows;
}

void LogWindow::deleteSelected()
{
    const QList<int> rows = selectedSourceRows();
    if (rows.isEmpty())
        return;
    QString what;
    if (rows.size() == 1) {
        const auto& q = model_->qso(rows.first());
        what = tr("Törlöd ezt a QSO-t: %1, %2 %3?")
                   .arg(QString::fromStdString(q.get("CALL")), model_->index(rows.first(), LogModel::Date).data().toString(),
                        model_->index(rows.first(), LogModel::Time).data().toString());
    } else {
        what = tr("Törlöd a kijelölt %1 QSO-t?").arg(rows.size());
    }
    what += "\n" + tr("A fájl csak mentéskor változik.");
    if (QMessageBox::question(this, tr("Törlés"), what) != QMessageBox::Yes)
        return;
    for (auto it = rows.crbegin(); it != rows.crend(); ++it)
        model_->removeRow(*it);
    setModified(true);
    fillFilterLists();
    updateStats();
}

void LogWindow::editSelected()
{
    const QList<int> rows = selectedSourceRows();
    if (rows.size() != 1)
        return;
    QsoEditDialog dlg(model_->qso(rows.first()), this);
    if (dlg.exec() == QDialog::Accepted)
        model_->replaceQso(rows.first(), dlg.result());   // dataChanged marks it modified
}

void LogWindow::setModified(bool on)
{
    modified_ = on;
    modLamp_->setState(on ? Lamp::State::Warn : Lamp::State::Off);
    saveBtn_->setEnabled(on);
    setStyleState(saveBtn_, "role", on ? "primary" : "");   // a lit button only when there is something to save
    revertBtn_->setEnabled(on);
    setWindowTitle(tr("FT-8 Next – Napló") + (on ? " *" : ""));
}

void LogWindow::fillFilterLists()
{
    auto refill = [](QComboBox* cb, const QString& all, const QStringList& items) {
        const QString cur = cb->currentData().toString();
        const QSignalBlocker block(cb);
        cb->clear();
        cb->addItem(all, QString());
        for (const QString& s : items)
            cb->addItem(s, s);
        cb->setCurrentIndex(std::max(0, cb->findData(cur)));
    };
    refill(band_, tr("Minden sáv"), model_->bands());
    refill(mode_, tr("Minden mód"), model_->modes());
    proxy_->setBand(band_->currentData().toString());
    proxy_->setMode(mode_->currentData().toString());
}

void LogWindow::updateStats()
{
    const int n = model_->rowCount();
    QSet<QString> countries, bands;
    for (int r = 0; r < n; ++r) {
        const QString c = model_->country(r);
        if (!c.isEmpty())
            countries.insert(c);
        const QString b = model_->index(r, LogModel::Band).data().toString();
        if (!b.isEmpty())
            bands.insert(b);
    }
    qsoCount_->setText(QString::number(n));
    dxccCount_->setText(QString::number(countries.size()));
    bandCount_->setText(QString::number(bands.size()));
    shownLabel_->setText(tr("Látható: %1 / %2").arg(proxy_->rowCount()).arg(n));
}

bool LogWindow::confirmClose()
{
    if (!modified_)
        return true;
    const auto b = QMessageBox::question(this, tr("Napló"), tr("A naplóban mentetlen változások vannak. Mented őket?"),
                                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                         QMessageBox::Save);
    if (b == QMessageBox::Cancel)
        return false;
    if (b == QMessageBox::Save)
        return save();
    revert();   // discard: next time the window shows the file again
    return true;
}

void LogWindow::closeEvent(QCloseEvent* e)
{
    if (!confirmClose()) {
        e->ignore();
        return;
    }
    QSettings s;
    s.setValue("log/geometry", saveGeometry());
    s.setValue("log/header", view_->horizontalHeader()->saveState());
    QWidget::closeEvent(e);
}

// ---- QsoEditDialog ----------------------------------------------------------------

QsoEditDialog::QsoEditDialog(const ft8::AdifQso& q, QWidget* parent) : QDialog(parent), orig_(q)
{
    setWindowTitle(tr("QSO: %1").arg(QString::fromStdString(q.get("CALL"))));
    table_ = new QTableWidget(static_cast<int>(q.fields.size()), 2);
    table_->setHorizontalHeaderLabels({tr("Mező"), tr("Érték")});
    table_->verticalHeader()->hide();
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    for (int i = 0; i < static_cast<int>(q.fields.size()); ++i) {
        const auto& f = q.fields[static_cast<size_t>(i)];
        table_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(f.name)));
        table_->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(f.value)));
    }
    table_->resizeColumnToContents(0);
    table_->setColumnWidth(0, table_->columnWidth(0) + 24);

    auto* add = new QPushButton(tr("Új mező"));
    auto* remove = new QPushButton(tr("Mező törlése"));
    remove->setProperty("role", "danger");
    connect(add, &QPushButton::clicked, this, [this] {
        const int r = table_->rowCount();
        table_->insertRow(r);
        table_->setItem(r, 0, new QTableWidgetItem);
        table_->setItem(r, 1, new QTableWidgetItem);
        table_->setCurrentCell(r, 0);
        table_->editItem(table_->item(r, 0));
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        QList<int> rows;
        for (const QModelIndex& i : table_->selectionModel()->selectedRows())
            rows << i.row();
        std::sort(rows.begin(), rows.end(), std::greater<int>());
        for (int r : rows)
            table_->removeRow(r);
    });
    auto* hint = new QLabel(tr("ADIF mezőnevek, pl. NAME, QTH, TX_PWR, QSL_RCVD. Üres érték: a mező törlődik."));
    hint->setObjectName("fieldLabel");
    hint->setWordWrap(true);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(box, &QDialogButtonBox::accepted, this, &QsoEditDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* row = new QHBoxLayout;
    row->addWidget(add);
    row->addWidget(remove);
    row->addStretch();
    auto* lay = new QVBoxLayout(this);
    lay->addWidget(table_, 1);
    lay->addLayout(row);
    lay->addWidget(hint);
    lay->addWidget(box);
    resize(520, 560);
}

ft8::AdifQso QsoEditDialog::result() const
{
    ft8::AdifQso q;
    for (int r = 0; r < table_->rowCount(); ++r) {
        const QString name = table_->item(r, 0) ? table_->item(r, 0)->text().trimmed().toUpper() : QString();
        const QString value = table_->item(r, 1) ? table_->item(r, 1)->text().trimmed() : QString();
        if (name.isEmpty() || value.isEmpty())
            continue;
        ft8::AdifField f{name.toStdString(), value.toStdString(), {}};
        for (const auto& o : orig_.fields)
            if (o.name == f.name && o.value == f.value)
                f.type = o.type;
        q.fields.push_back(std::move(f));
    }
    return q;
}

void QsoEditDialog::accept()
{
    static const QRegularExpression re("^[A-Za-z0-9_]+$");
    QSet<QString> seen;
    bool hasCall = false;
    for (int r = 0; r < table_->rowCount(); ++r) {
        const QString name = table_->item(r, 0) ? table_->item(r, 0)->text().trimmed().toUpper() : QString();
        const QString value = table_->item(r, 1) ? table_->item(r, 1)->text().trimmed() : QString();
        if (name.isEmpty() && value.isEmpty())
            continue;
        if (!re.match(name).hasMatch()) {
            QMessageBox::warning(this, windowTitle(), tr("Érvénytelen mezőnév: „%1”").arg(name));
            return;
        }
        if (seen.contains(name)) {
            QMessageBox::warning(this, windowTitle(), tr("A(z) %1 mező kétszer szerepel.").arg(name));
            return;
        }
        seen.insert(name);
        if (name == "CALL" && !value.isEmpty())
            hasCall = true;
    }
    if (!hasCall) {
        QMessageBox::warning(this, windowTitle(), tr("A QSO-hoz hívójel (CALL) kell."));
        return;
    }
    QDialog::accept();
}
