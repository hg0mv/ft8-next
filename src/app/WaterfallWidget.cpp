// SPDX-License-Identifier: GPL-3.0-or-later
#include "WaterfallWidget.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <cstring>

WaterfallWidget::WaterfallWidget(QWidget* parent) : QWidget(parent)
{
    setMinimumHeight(120);
    setMouseTracking(true);
    setToolTip(tr("Bal klikk: vételi frekvencia · Shift + bal klikk vagy jobb klikk: adási frekvencia · "
                  "Görgő: fényerő"));
}

void WaterfallWidget::setRange(double fMin, double fMax)
{
    fMin_ = fMin;
    fMax_ = fMax;
    update();
}

void WaterfallWidget::setRxFreq(int hz)
{
    rx_ = hz;
    update();
}

void WaterfallWidget::setTxFreq(int hz)
{
    tx_ = hz;
    update();
}

void WaterfallWidget::setLevels(float floorDb, float spanDb)
{
    floor_ = floorDb;
    span_ = spanDb;
    autoFloor_ = false;
}

int WaterfallWidget::freqToX(double f) const
{
    return static_cast<int>(std::lround((f - fMin_) / (fMax_ - fMin_) * width()));
}

double WaterfallWidget::xToFreq(int x) const
{
    return fMin_ + double(x) / std::max(1, width()) * (fMax_ - fMin_);
}

QRgb WaterfallWidget::colour(float v) const
{
    // Faceplate ramp: near-black -> deep teal -> sea green -> amber -> pale yellow.
    v = std::clamp(v, 0.0f, 1.0f);
    static const float stops[][3] = {{0.03f, 0.05f, 0.045f}, {0.07f, 0.24f, 0.22f}, {0.20f, 0.52f, 0.44f},
                                     {1.00f, 0.62f, 0.22f}, {1.0f, 0.93f, 0.70f}};
    const float p = v * 4.0f;
    const int i = std::min(3, static_cast<int>(p));
    const float t = p - i;
    auto mix = [&](int c) { return static_cast<int>(255 * (stops[i][c] * (1 - t) + stops[i + 1][c] * t)); };
    return qRgb(mix(0), mix(1), mix(2));
}

void WaterfallWidget::addLine(const std::vector<float>& db, double binHz)
{
    const int w = width();
    const int h = height() - scaleHeight_;
    if (w <= 0 || h <= 0)
        return;
    if (image_.size() != QSize(w, h)) {
        image_ = QImage(w, h, QImage::Format_RGB32);
        image_.fill(colour(0));
    }
    // Scroll down by one line.
    std::memmove(image_.scanLine(1), image_.scanLine(0), static_cast<size_t>(image_.bytesPerLine()) * (h - 1));

    std::vector<float> line(w);
    for (int x = 0; x < w; ++x) {
        const double f0 = xToFreq(x), f1 = xToFreq(x + 1);
        int b0 = static_cast<int>(f0 / binHz), b1 = std::max(b0 + 1, static_cast<int>(f1 / binHz));
        float m = -200;
        for (int b = b0; b < b1 && b < static_cast<int>(db.size()); ++b)
            m = std::max(m, db[b]);
        line[x] = m;
    }
    if (autoFloor_) {
        std::vector<float> tmp = line;
        std::nth_element(tmp.begin(), tmp.begin() + tmp.size() / 3, tmp.end());
        const float f = tmp[tmp.size() / 3];
        avgFloor_ = avgFloor_ == 0 ? f : 0.95f * avgFloor_ + 0.05f * f;
        floor_ = avgFloor_ - 3.0f;
    }
    auto* row = reinterpret_cast<QRgb*>(image_.scanLine(0));
    for (int x = 0; x < w; ++x)
        row[x] = colour((line[x] - floor_) / span_);
    update();
}

void WaterfallWidget::addTxLine()
{
    const int w = width();
    const int h = height() - scaleHeight_;
    if (w <= 0 || h <= 0)
        return;
    if (image_.size() != QSize(w, h)) {
        image_ = QImage(w, h, QImage::Format_RGB32);
        image_.fill(colour(0));
    }
    std::memmove(image_.scanLine(1), image_.scanLine(0), static_cast<size_t>(image_.bytesPerLine()) * (h - 1));
    auto* row = reinterpret_cast<QRgb*>(image_.scanLine(0));
    for (int x = 0; x < w; ++x)
        row[x] = qRgb(42, 18, 24);
    update();
}

void WaterfallWidget::addSlotMarker()
{
    if (image_.isNull())
        return;
    auto* row = reinterpret_cast<QRgb*>(image_.scanLine(0));
    for (int x = 0; x < image_.width(); x += 4)
        row[x] = qRgb(120, 120, 120);
}

void WaterfallWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    // The scale strip is part of the dark display in both themes.
    const QColor chrome(0x0b, 0x0d, 0x0b);
    const QColor tick(0x8a, 0x84, 0x70);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(rect()), 8, 8);
    p.setClipPath(clip);
    p.fillRect(rect(), chrome);
    p.fillRect(QRect(0, scaleHeight_, width(), height() - scaleHeight_), QColor(colour(0)));
    // Frequency scale
    p.setPen(tick);
    QFont f = font();
    f.setPointSizeF(f.pointSizeF() * 0.85);
    p.setFont(f);
    const int step = (fMax_ - fMin_) > 2000 ? 500 : 250;
    for (int hz = static_cast<int>(std::ceil(fMin_ / 100.0) * 100); hz <= fMax_; hz += 100) {
        const int x = freqToX(hz);
        const bool major = hz % step == 0;
        p.drawLine(x, scaleHeight_ - (major ? 8 : 4), x, scaleHeight_);
        if (major)
            p.drawText(QRect(x - 30, 0, 60, scaleHeight_ - 8), Qt::AlignCenter, QString::number(hz));
    }
    if (!image_.isNull())
        p.drawImage(0, scaleHeight_, image_);

    // Markers: a signal is signalWidth_ Hz wide starting at the marker frequency.
    // A faint column over the waterfall shows where RX / TX sit.
    auto column = [&](int hz, QColor c) {
        const int x0 = freqToX(hz), x1 = freqToX(hz + signalWidth_);
        c.setAlpha(26);
        p.fillRect(QRect(x0, scaleHeight_, std::max(1, x1 - x0), height() - scaleHeight_), c);
    };
    column(rx_, QColor(0x6f, 0xd0, 0x8c));
    if (tx_ != rx_)
        column(tx_, QColor(0xff, 0x6b, 0x5a));
    auto marker = [&](int hz, QColor c, int y0, int y1) {
        const int x0 = freqToX(hz), x1 = freqToX(hz + signalWidth_);
        c.setAlpha(220);
        p.setPen(QPen(c, 2));
        p.drawLine(x0, y0, x0, y1);
        p.drawLine(x1, y0, x1, y1);
        p.drawLine(x0, y0, x1, y0);
    };
    marker(rx_, QColor(0x6f, 0xd0, 0x8c), scaleHeight_ - 6, scaleHeight_ + 4);
    marker(tx_, QColor(0xff, 0x6b, 0x5a), scaleHeight_ - 2, scaleHeight_ + 8);
}

void WaterfallWidget::resizeEvent(QResizeEvent*)
{
    image_ = QImage();
}

void WaterfallWidget::mousePressEvent(QMouseEvent* e)
{
    const int hz = static_cast<int>(std::lround(xToFreq(static_cast<int>(e->position().x()))));
    const bool tx = e->button() == Qt::RightButton || (e->modifiers() & Qt::ShiftModifier);
    if (tx)
        emit txFreqPicked(hz);
    else if (e->button() == Qt::LeftButton)
        emit rxFreqPicked(hz);
}

void WaterfallWidget::wheelEvent(QWheelEvent* e)
{
    // Wheel adjusts contrast: shift the colour floor.
    autoFloor_ = false;
    floor_ += e->angleDelta().y() > 0 ? -1.0f : 1.0f;
    e->accept();
}
