// SPDX-License-Identifier: GPL-3.0-or-later
#include "CabrilloDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>

#include <algorithm>

namespace {

QString date(const std::string& yyyymmdd)
{
    const QString d = QString::fromStdString(yyyymmdd);
    return d.left(4) + "-" + d.mid(4, 2) + "-" + d.mid(6, 2);
}

} // namespace

CabrilloDialog::CabrilloDialog(const ft8::AdifLog& log, QWidget* parent)
    : QDialog(parent), log_(log), events_(ft8::contestEvents(log))
{
    setWindowTitle(tr("Cabrillo-export"));
    std::reverse(events_.begin(), events_.end());   // the latest contest first
    auto* form = new QFormLayout(this);
    event_ = new QComboBox;
    for (const auto& e : events_) {
        QString days = date(e.firstDate);
        if (e.lastDate != e.firstDate)
            days += " – " + date(e.lastDate);
        event_->addItem(tr("%1, %2 (%3 QSO)").arg(QString::fromStdString(e.id), days).arg(e.qsos.size()));
    }
    form->addRow(tr("Verseny:"), event_);

    QSettings s;
    auto line = [&](const QString& label, const QString& value) {
        auto* w = new QLineEdit(value);
        form->addRow(label, w);
        return w;
    };
    auto choice = [&](const QString& label, const QStringList& items, const char* key) {
        auto* w = new QComboBox;
        w->addItems(items);
        w->setCurrentText(s.value(key, items.first()).toString());
        form->addRow(label, w);
        return w;
    };
    contest_ = line(tr("Verseny neve a fájlban:"), {});
    contest_->setToolTip(tr("Ellenőrizd a versenykiírásban: a beküldő oldal pontosan ezt a nevet várja."));
    call_ = line(tr("Hívójel:"), s.value("station/call").toString());
    grid_ = line(tr("Lokátor:"), s.value("station/grid").toString());
    location_ = line(tr("Helyszín (szekció, DX):"), s.value("cabrillo/location", "DX").toString());
    // The Cabrillo values themselves are not translated.
    operator_ = choice(tr("Operátor kategória:"), {"SINGLE-OP", "MULTI-OP", "CHECKLOG"}, "cabrillo/operator");
    power_ = choice(tr("Teljesítmény:"), {"LOW", "HIGH", "QRP"}, "cabrillo/power");
    assisted_ = choice(tr("Segítség:"), {"NON-ASSISTED", "ASSISTED"}, "cabrillo/assisted");
    name_ = line(tr("Név:"), s.value("cabrillo/name").toString());
    club_ = line(tr("Klub:"), s.value("cabrillo/club").toString());

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto* write = buttons->addButton(tr("Mentés fájlba…"), QDialogButtonBox::AcceptRole);
    write->setProperty("role", "primary");
    write->setEnabled(!events_.empty());
    connect(buttons, &QDialogButtonBox::accepted, this, &CabrilloDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    form->addRow(buttons);

    auto fillName = [this](int i) {
        if (i >= 0 && i < static_cast<int>(events_.size()))
            contest_->setText(QString::fromStdString(ft8::cabrilloContestName(events_[static_cast<size_t>(i)].id)));
    };
    connect(event_, &QComboBox::currentIndexChanged, this, fillName);
    fillName(event_->currentIndex());
    resize(520, sizeHint().height());
}

QString CabrilloDialog::text(int* skipped) const
{
    const int i = event_->currentIndex();
    if (i < 0 || i >= static_cast<int>(events_.size()))
        return {};
    ft8::CabrilloHeader h;
    h.contest = contest_->text().trimmed().toStdString();
    h.call = call_->text().trimmed().toStdString();
    h.gridLocator = grid_->text().trimmed().toStdString();
    h.location = location_->text().trimmed().toStdString();
    h.categoryOperator = operator_->currentText().toStdString();
    h.categoryPower = power_->currentText().toStdString();
    h.categoryAssisted = assisted_->currentText().toStdString();
    h.name = name_->text().trimmed().toStdString();
    h.club = club_->text().trimmed().toStdString();
    return QString::fromStdString(ft8::writeCabrillo(h, log_, events_[static_cast<size_t>(i)], skipped));
}

void CabrilloDialog::save()
{
    QSettings s;
    s.setValue("cabrillo/location", location_->text());
    s.setValue("cabrillo/operator", operator_->currentText());
    s.setValue("cabrillo/power", power_->currentText());
    s.setValue("cabrillo/assisted", assisted_->currentText());
    s.setValue("cabrillo/name", name_->text());
    s.setValue("cabrillo/club", club_->text());

    QString suggested = call_->text().trimmed().toUpper() + "-" + contest_->text().trimmed();
    suggested.replace('/', '-');
    const QString path = QFileDialog::getSaveFileName(this, tr("Cabrillo-export"), suggested + ".log",
                                                      tr("Cabrillo napló (*.log *.cbr)"));
    if (path.isEmpty())
        return;
    int skipped = 0;
    const QByteArray data = text(&skipped).toUtf8();
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) {
        QMessageBox::warning(this, tr("Cabrillo-export"), tr("Nem sikerült írni: %1").arg(path));
        return;
    }
    if (skipped)
        QMessageBox::warning(this, tr("Cabrillo-export"),
                             tr("%1 QSO-ból hiányzik a versenycsere, ezek kimaradtak a fájlból. A naplóablakban "
                                "(Minden mező) pótolhatók.").arg(skipped));
    accept();
}
