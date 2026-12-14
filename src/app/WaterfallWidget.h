// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - scrolling waterfall with RX/TX frequency markers.
#pragma once
#include <QImage>
#include <QWidget>
#include <vector>

class WaterfallWidget : public QWidget {
    Q_OBJECT
public:
    explicit WaterfallWidget(QWidget* parent = nullptr);

    void setRange(double fMin, double fMax);
    void setRxFreq(int hz);
    void setTxFreq(int hz);
    void setSignalWidth(int hz) { signalWidth_ = hz; update(); }
    // Power spectrum in dB, bins spanning 0..binHz*size().
    void addLine(const std::vector<float>& db, double binHz);
    // While we transmit the input only hears our own signal: draw a plain
    // band instead and keep the automatic level untouched.
    void addTxLine();
    void addSlotMarker();
    void setLevels(float floorDb, float spanDb);
    // Brightness offset in dB: positive values lower the colour floor.
    void setBrightness(int db) { brightness_ = static_cast<float>(db); }

signals:
    void rxFreqPicked(int hz);
    void txFreqPicked(int hz);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;

private:
    int freqToX(double f) const;
    double xToFreq(int x) const;
    QRgb colour(float v) const;

    QImage image_;
    double fMin_ = 0, fMax_ = 3000;
    int signalWidth_ = 50;   // Hz, width of the RX/TX markers
    int rx_ = 1500, tx_ = 1500;
    float floor_ = -10, span_ = 40;
    bool autoFloor_ = true;
    float avgFloor_ = 0;
    float brightness_ = 0;
    int scaleHeight_ = 22;
};
