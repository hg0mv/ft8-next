// SPDX-License-Identifier: GPL-3.0-or-later
#include "Nixie.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include <array>
#include <cmath>

namespace {

// Cathode shapes in a unit box (x right, y down, both 0..1), in the spirit
// of the classic IN-14 / IN-12 tubes.
QPainterPath digitPath(int d)
{
    QPainterPath p;
    switch (d) {
    case 0:
        p.addEllipse(QRectF(0, 0, 1, 1));
        break;
    case 1:
        p.moveTo(0.28, 0.16);
        p.lineTo(0.55, 0);
        p.lineTo(0.55, 1);
        break;
    case 2: {
        const QRectF r(0.02, 0, 0.96, 0.56);
        p.arcMoveTo(r, 155);
        p.arcTo(r, 155, -200);
        p.lineTo(0.02, 1);
        p.lineTo(1, 1);
        break;
    }
    case 3: {
        p.moveTo(0.05, 0);
        p.lineTo(0.95, 0);
        p.lineTo(0.42, 0.40);
        const QRectF r(0, 0.40, 1, 0.60);
        p.arcTo(r, 120, -295);
        break;
    }
    case 4:
        p.moveTo(0.72, 1);
        p.lineTo(0.72, 0);
        p.lineTo(0, 0.70);
        p.lineTo(1, 0.70);
        break;
    case 5: {
        p.moveTo(0.92, 0);
        p.lineTo(0.14, 0);
        p.lineTo(0.08, 0.46);
        const QRectF r(0, 0.38, 1, 0.62);
        p.arcTo(r, 140, -295);
        break;
    }
    case 6: {
        const QRectF r(0, 0.42, 1, 0.58);
        p.moveTo(0.86, 0.02);
        p.cubicTo(0.30, 0.0, 0.0, 0.30, 0.0, 0.71);
        p.addEllipse(r);
        break;
    }
    case 7:
        p.moveTo(0, 0);
        p.lineTo(1, 0);
        p.lineTo(0.34, 1);
        break;
    case 8:
        p.addEllipse(QRectF(0.08, 0, 0.84, 0.46));
        p.addEllipse(QRectF(0, 0.44, 1, 0.56));
        break;
    case 9: {
        p.addEllipse(QRectF(0, 0, 1, 0.58));
        p.moveTo(1.0, 0.29);
        p.cubicTo(1.0, 0.70, 0.70, 0.98, 0.14, 0.98);
        break;
    }
    default:
        break;
    }
    return p;
}

const std::array<QPainterPath, 10>& digitPaths()
{
    static const std::array<QPainterPath, 10> paths = [] {
        std::array<QPainterPath, 10> a;
        for (int i = 0; i < 10; ++i)
            a[i] = digitPath(i);
        return a;
    }();
    return paths;
}

// Neon glow: wide faint passes, then a hot core.
void strokeGlow(QPainter& p, const QPainterPath& path, double w)
{
    struct Pass { double scale; QColor c; };
    static const Pass passes[] = {
        {5.0, QColor(255, 90, 20, 18)},
        {3.0, QColor(255, 100, 25, 40)},
        {1.8, QColor(255, 120, 40, 110)},
        {1.0, QColor(255, 170, 90, 255)},
        {0.4, QColor(255, 236, 200, 255)},
    };
    for (const auto& ps : passes) {
        QPen pen(ps.c, w * ps.scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.strokePath(path, pen);
    }
}

void glowDot(QPainter& p, QPointF c, double r, bool lit)
{
    if (!lit) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(90, 70, 60, 70));
        p.drawEllipse(c, r, r);
        return;
    }
    QRadialGradient g(c, r * 4);
    g.setColorAt(0, QColor(255, 140, 60, 150));
    g.setColorAt(1, QColor(255, 90, 20, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(c, r * 4, r * 4);
    p.setBrush(QColor(255, 200, 140));
    p.drawEllipse(c, r, r);
    p.setBrush(QColor(255, 240, 215));
    p.drawEllipse(c, r * 0.45, r * 0.45);
}

} // namespace

NixieDisplay::NixieDisplay(int tubeHeight, QWidget* parent)
    : QWidget(parent), h_(tubeHeight)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAttribute(Qt::WA_TranslucentBackground);
}

void NixieDisplay::setTubeHeight(int h)
{
    h_ = h;
    updateGeometry();
    update();
}

void NixieDisplay::setText(const QString& text)
{
    if (text == text_)
        return;
    const bool resize = text.size() != text_.size();
    text_ = text;
    setAccessibleName(text);
    if (resize)
        updateGeometry();
    update();
}

QList<NixieDisplay::Cell> NixieDisplay::cells() const
{
    QList<Cell> out;
    for (const QChar ch : text_) {
        if (ch.isDigit()) {
            out.append({Cell::Digit, ch.digitValue(), false});
        } else if (ch == '.' || ch == ',') {
            if (!out.isEmpty() && out.last().kind == Cell::Digit)
                out.last().dp = true;
        } else if (ch == ':') {
            out.append({Cell::Colon, -1, false});
        } else {
            out.append({Cell::Blank, -1, false});
        }
    }
    return out;
}

QSize NixieDisplay::sizeHint() const
{
    double w = 0;
    const auto cs = cells();
    for (int i = 0; i < cs.size(); ++i) {
        w += cs[i].kind == Cell::Colon ? colonWidth() : tubeWidth();
        if (i)
            w += gap();
    }
    return {int(std::ceil(std::max(w, tubeWidth()))), h_};
}

void NixieDisplay::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double tw = tubeWidth(), h = h_;
    const double stroke = std::max(1.2, h * 0.032);
    double x = 0;

    for (const Cell& c : cells()) {
        if (c.kind == Cell::Colon) {
            const double cx = x + colonWidth() / 2, r = std::max(1.6, h * 0.04);
            glowDot(p, QPointF(cx, h * 0.38), r, true);
            glowDot(p, QPointF(cx, h * 0.66), r, true);
            x += colonWidth() + gap();
            continue;
        }

        // Glass envelope: rounded top like a side-view tube.
        const QRectF tube(x + 0.5, 0.5, tw - 1, h - 1);
        QPainterPath glass;
        glass.addRoundedRect(tube, tw * 0.34, tw * 0.34);
        QLinearGradient bg(tube.topLeft(), tube.topRight());
        bg.setColorAt(0.0, QColor(46, 34, 28));
        bg.setColorAt(0.18, QColor(20, 13, 10));
        bg.setColorAt(0.82, QColor(18, 12, 9));
        bg.setColorAt(1.0, QColor(40, 30, 24));
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawPath(glass);

        p.save();
        p.setClipPath(glass);
        // Warm backlight of the lit cathode inside the glass.
        if (c.kind == Cell::Digit) {
            QRadialGradient warm(tube.center(), tw * 0.75);
            warm.setColorAt(0, QColor(255, 110, 30, 60));
            warm.setColorAt(1, QColor(255, 90, 20, 0));
            p.setBrush(warm);
            p.drawRect(tube);
        }
        // Hexagonal anode mesh.
        p.setPen(QPen(QColor(170, 140, 110, 26), 0.8));
        const double s = h * 0.07;
        for (double yy = 0, row = 0; yy < h + s; yy += s * 0.866, ++row) {
            for (double xx = x - s + (int(row) % 2 ? s / 2 : 0); xx < x + tw + s; xx += s) {
                QPolygonF hex;
                for (int k = 0; k < 6; ++k) {
                    const double a = M_PI / 3 * k + M_PI / 6;
                    hex << QPointF(xx + s * 0.5 * std::cos(a), yy + s * 0.5 * std::sin(a));
                }
                p.drawPolygon(hex);
            }
        }
        // Cathode stack: digits share a box in the middle of the tube.
        const QRectF box(x + tw * 0.2, h * 0.14, tw * 0.6, h * 0.66);
        QTransform t;
        t.translate(box.left(), box.top());
        t.scale(box.width(), box.height());
        const auto& paths = digitPaths();
        for (int d = 0; d < 10; ++d) {
            if (d == c.digit)
                continue;
            p.strokePath(t.map(paths[d]), QPen(QColor(110, 92, 80, 46), stroke * 0.8, Qt::SolidLine, Qt::RoundCap));
        }
        if (c.kind == Cell::Digit && c.digit >= 0)
            strokeGlow(p, t.map(paths[c.digit]), stroke);
        // Decimal point at the lower right.
        glowDot(p, QPointF(x + tw * 0.86, h * 0.80), std::max(1.4, h * 0.03), c.dp);
        // Glass highlight.
        QLinearGradient hl(QPointF(x, 0), QPointF(x + tw * 0.3, 0));
        hl.setColorAt(0, QColor(255, 235, 210, 0));
        hl.setColorAt(0.5, QColor(255, 235, 210, 26));
        hl.setColorAt(1, QColor(255, 235, 210, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(hl);
        p.drawRect(QRectF(x + tw * 0.08, h * 0.08, tw * 0.22, h * 0.7));
        p.restore();

        // Base and rim.
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(120, 100, 85, 90), 1));
        p.drawPath(glass);
        p.setPen(Qt::NoPen);
        QLinearGradient base(QPointF(0, h * 0.9), QPointF(0, h));
        base.setColorAt(0, QColor(30, 26, 22));
        base.setColorAt(1, QColor(10, 9, 8));
        p.setBrush(base);
        p.save();
        p.setClipPath(glass);
        p.drawRect(QRectF(x, h * 0.9, tw, h * 0.1));
        p.restore();

        x += tw + gap();
    }
}
