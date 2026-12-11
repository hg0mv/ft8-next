// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - band monitor window: an amber LCD panel with one row per band.
#pragma once

#include "core/bandwatch.hpp"

#include <QWidget>

class BandWatch;
class QCheckBox;
class QLabel;
class QPushButton;

// The painted LCD panel: band, lamp, then "they hear me" and "near me" columns.
class BandChart : public QWidget {
    Q_OBJECT
public:
    explicit BandChart(QWidget* parent = nullptr);
    void setData(const std::vector<ft8::BandActivity>& heardMe, const std::vector<ft8::BandActivity>& nearMe);
    void setCurrentBand(const QString& band);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void bandActivated(const QString& band);

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    bool event(QEvent* e) override;

private:
    int rowHeight() const;
    int headerHeight() const;
    int rowAt(int y) const;
    QString tooltipFor(int row, int column) const;

    std::vector<ft8::BandActivity> heard_, near_;
    QString current_;
};

class BandWatchWindow : public QWidget {
    Q_OBJECT
public:
    BandWatchWindow(BandWatch* watch, QWidget* parent = nullptr);
    BandChart* chart() const { return chart_; }
    void setCurrentBand(const QString& band) { chart_->setCurrentBand(band); }

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    void refresh();
    void updateFooter();

    BandWatch* watch_;
    BandChart* chart_;
    QCheckBox* enable_;
    QPushButton* now_;
    QLabel* status_;
    QLabel* times_;
};
