// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - map window: the map plus its view options.
#pragma once

#include "MapWidget.h"

class MapWindow : public QWidget {
    Q_OBJECT
public:
    explicit MapWindow(QWidget* parent = nullptr);
    MapWidget* map() const { return map_; }
    // After a band change: a bar above the map offers to clear the stations
    // of the previous band. Nothing is cleared without the button.
    void offerClear(const QString& band);
    void hideClearOffer();

signals:
    void clearRequested();

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    MapWidget* map_;
    class QFrame* offer_;
    class QLabel* offerText_;
};
