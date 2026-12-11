// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - clock check window: verdict, system / NTP / DT details and a
// per-slot DT plot.
#pragma once
#include <QWidget>

class QLabel;
class QPushButton;
class TimeSync;
class DtPlot;

class TimeSyncWindow : public QWidget {
    Q_OBJECT
public:
    TimeSyncWindow(TimeSync* sync, QWidget* parent = nullptr);

private:
    void refresh();

    TimeSync* sync_;
    QLabel *verdict_, *explain_, *daemon_, *chrony_, *ntp_, *dtMedian_, *dtMean_, *dtCount_, *tips_;
    QPushButton* measure_;
    DtPlot* plot_;
};
