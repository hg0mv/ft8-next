// SPDX-License-Identifier: GPL-3.0-or-later
#include "MapWindow.h"

#include "Theme.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QVBoxLayout>

MapWindow::MapWindow(QWidget* parent) : QWidget(parent, Qt::Window)
{
    setWindowTitle(tr("FT-8 Next – Térkép"));
    map_ = new MapWidget;

    QSettings s;
    auto* proj = new QComboBox;
    proj->addItem(tr("Tőlem nézve (azimutális)"));
    proj->addItem(tr("Világtérkép"));
    proj->setToolTip(tr("Az azimutális vetületben minden irány és távolság a saját QTH-dtól valódi: "
                        "ezt az irányt kell beállítani az antennán."));
    auto* win = new QComboBox;
    for (int m : {5, 15, 30, 60, 180})
        win->addItem(tr("%1 perc").arg(m), m);
    auto* night = new QCheckBox(tr("Nappal/éjszaka"));
    auto* cq = new QCheckBox(tr("Csak CQ"));

    connect(proj, &QComboBox::currentIndexChanged, this, [this](int i) {
        map_->setProjection(i == 0 ? MapWidget::Projection::Azimuthal : MapWidget::Projection::World);
        QSettings().setValue("map/projection", i);
    });
    connect(win, &QComboBox::currentIndexChanged, this, [this, win](int) {
        map_->setWindowMinutes(win->currentData().toInt());
        QSettings().setValue("map/minutes", win->currentData().toInt());
    });
    connect(night, &QCheckBox::toggled, this, [this](bool on) {
        map_->setShowNight(on);
        QSettings().setValue("map/night", on);
    });
    connect(cq, &QCheckBox::toggled, this, [this](bool on) {
        map_->setCqOnly(on);
        QSettings().setValue("map/cqOnly", on);
    });

    proj->setCurrentIndex(s.value("map/projection", 0).toInt());
    map_->setProjection(proj->currentIndex() == 0 ? MapWidget::Projection::Azimuthal : MapWidget::Projection::World);
    win->setCurrentIndex(std::max(0, win->findData(s.value("map/minutes", 30).toInt())));
    map_->setWindowMinutes(win->currentData().toInt());
    night->setChecked(s.value("map/night", true).toBool());
    map_->setShowNight(night->isChecked());
    cq->setChecked(s.value("map/cqOnly", false).toBool());
    map_->setCqOnly(cq->isChecked());

    auto* bar = new QHBoxLayout;
    bar->addWidget(proj);
    bar->addWidget(new QLabel(tr("Időablak:")));
    bar->addWidget(win);
    bar->addWidget(night);
    bar->addWidget(cq);
    bar->addStretch();
    auto* hint = new QLabel(tr("Görgő: nagyítás · húzás: mozgatás · dupla kattintás: hívás / alapnézet"));
    hint->setStyleSheet(QStringLiteral("color: %1").arg(Theme::make().muted.name()));
    bar->addWidget(hint);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->addLayout(bar);
    lay->addWidget(map_, 1);

    resize(1000, 760);
    restoreGeometry(s.value("map/geometry").toByteArray());
}

void MapWindow::closeEvent(QCloseEvent* e)
{
    QSettings().setValue("map/geometry", saveGeometry());
    QWidget::closeEvent(e);
}
