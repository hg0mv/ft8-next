// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - map window: the map plus its view options.
#pragma once

#include "MapWidget.h"

class MapWindow : public QWidget {
    Q_OBJECT
public:
    explicit MapWindow(QWidget* parent = nullptr);
    MapWidget* map() const { return map_; }

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    MapWidget* map_;
};
