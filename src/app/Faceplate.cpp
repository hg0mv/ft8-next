// SPDX-License-Identifier: GPL-3.0-or-later
#include "Faceplate.h"
#include <QKeyEvent>
#include <QMouseEvent>

#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <cmath>
#include <QRadialGradient>

namespace faceplate {

static QString g_lcd;

void loadFonts()
{
    const int id = QFontDatabase::addApplicationFont(":/fonts/ShareTechMono-Regular.ttf");
    const QStringList fams = id >= 0 ? QFontDatabase::applicationFontFamilies(id) : QStringList();
    g_lcd = fams.isEmpty() ? QStringLiteral("monospace") : fams.first();
}

QString lcdFamily()
{
    if (g_lcd.isEmpty())
        loadFonts();
    return g_lcd;
}

QFont captionFont(const QFont& base)
{
    QFont f = base;
    f.setPointSizeF(base.pointSizeF() * 0.78);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 1.4);
    f.setCapitalization(QFont::AllUppercase);
    f.setWeight(QFont::DemiBold);
    return f;
}

} // namespace faceplate

namespace {
bool activates(const QKeyEvent* e)
{
    return e->key() == Qt::Key_Space || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter;
}

// Where the keyboard is.
void focusFrame(QWidget* w, QPainter& p)
{
    if (!w->hasFocus())
        return;
    p.resetTransform();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0xff, 0xc9, 0x76), 1));
    p.drawRoundedRect(QRectF(w->rect()).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
}
} // namespace

// ---- Lamp

Lamp::Lamp(const QString& caption, QWidget* parent)
    : QWidget(parent)
    , caption_(caption)
{
    setFont(faceplate::captionFont(font()));
}

void Lamp::setState(State s)
{
    if (s == state_)
        return;
    state_ = s;
    update();
}

void Lamp::keyPressEvent(QKeyEvent* e)
{
    if (onClick_ && activates(e))
        onClick_();
    else
        QWidget::keyPressEvent(e);
}

void Lamp::setOnClick(std::function<void()> f)
{
    onClick_ = std::move(f);
    setFocusPolicy(onClick_ ? Qt::TabFocus : Qt::NoFocus);
    setAccessibleName(caption_);
    setCursor(onClick_ ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void Lamp::mouseReleaseEvent(QMouseEvent* e)
{
    if (onClick_ && e->button() == Qt::LeftButton && rect().contains(e->position().toPoint()))
        onClick_();
    QWidget::mouseReleaseEvent(e);
}

QSize Lamp::sizeHint() const
{
    const QFontMetrics fm(font());
    return {fm.horizontalAdvance(caption_.toUpper()) + 26, std::max(16, fm.height() + 2)};
}

void Lamp::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QColor c;
    bool glow = true;
    switch (state_) {
    case State::Off: c = QColor(0x3a, 0x34, 0x2c); glow = false; break;
    case State::Ok: c = QColor(0x6f, 0xd0, 0x8c); break;
    case State::Warn: c = QColor(0xff, 0xb5, 0x47); break;
    case State::Bad: c = QColor(0xff, 0x6b, 0x5a); break;
    case State::Tx: c = QColor(0xff, 0x4a, 0x3a); break;
    }
    const QPointF ctr(7.5, height() / 2.0);
    if (glow) {
        QRadialGradient g(ctr, 8);
        QColor a = c;
        a.setAlpha(110);
        g.setColorAt(0, a);
        a.setAlpha(0);
        g.setColorAt(1, a);
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawEllipse(ctr, 8, 8);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(ctr, 4.5, 4.5);
    p.setPen(palette().color(QPalette::WindowText));
    p.drawText(QRect(20, 0, width() - 20, height()), Qt::AlignVCenter | Qt::AlignLeft, caption_);
    focusFrame(this, p);
}

// ---- SegmentMeter

SegmentMeter::SegmentMeter(int segments, QWidget* parent)
    : QWidget(parent)
    , n_(segments)
{
    setMinimumHeight(8);
}

void SegmentMeter::setValue(double v)
{
    v = std::clamp(v, 0.0, 1.0);
    if (std::abs(v - v_) < 1e-3)
        return;
    v_ = v;
    update();
}

void SegmentMeter::setColours(QColor low, QColor high, QColor off)
{
    low_ = low;
    high_ = high;
    off_ = off;
    update();
}

void SegmentMeter::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double gap = 2.5;
    const double w = (width() - gap * (n_ - 1)) / n_;
    const int lit = static_cast<int>(std::lround(v_ * n_));
    p.setPen(Qt::NoPen);
    for (int i = 0; i < n_; ++i) {
        p.setBrush(i < lit ? (i < n_ * 0.7 ? low_ : high_) : off_);
        p.drawRoundedRect(QRectF(i * (w + gap), 0, w, height()), 1.5, 1.5);
    }
}

// ---- StepLeds

StepLeds::StepLeds(const QStringList& labels, QWidget* parent)
    : QWidget(parent)
    , labels_(labels)
{
    QFont f = faceplate::captionFont(font());
    f.setFamily(faceplate::lcdFamily());
    setFont(f);
}

void StepLeds::setProgress(int done, int current)
{
    if (done == done_ && current == current_)
        return;
    done_ = done;
    current_ = current;
    update();
}

void StepLeds::setColours(QColor done, QColor current, QColor off, QColor text, QColor dim)
{
    doneC_ = done;
    curC_ = current;
    offC_ = off;
    text_ = text;
    dim_ = dim;
    update();
}

QSize StepLeds::sizeHint() const
{
    return {300, QFontMetrics(font()).height() + 14};
}

void StepLeds::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int n = static_cast<int>(labels_.size());
    const double gap = 6;
    const double w = (width() - gap * (n - 1)) / n;
    for (int i = 0; i < n; ++i) {
        const bool isDone = i < done_, isCur = i == current_;
        const QColor c = isCur ? curC_ : (isDone ? doneC_ : offC_);
        const QRectF bar(i * (w + gap), 2, w, 6);
        if (isDone || isCur) {
            QColor g = c;
            g.setAlpha(70);
            p.setPen(Qt::NoPen);
            p.setBrush(g);
            p.drawRoundedRect(bar.adjusted(-1.5, -2, 1.5, 2), 4, 4);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(bar, 3, 3);
        p.setPen(isDone || isCur ? text_ : dim_);
        p.drawText(QRectF(i * (w + gap), 10, w, height() - 10), Qt::AlignHCenter | Qt::AlignTop, labels_[i]);
    }
}

// ---- LogoMark

LogoMark::LogoMark(QWidget* parent)
    : QWidget(parent)
{
    setFixedSize(sizeHint());
}

void LogoMark::setColour(QColor c)
{
    c_ = c;
    update();
}

void LogoMark::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    static const int tones[] = {3, 1, 4, 0, 6, 5, 2};   // FT8 Costas array
    const double w = 6, gap = 2;
    p.setPen(Qt::NoPen);
    p.setBrush(c_);
    for (int i = 0; i < 7; ++i) {
        const double h = 3 + tones[i] * 3.4;
        p.drawRoundedRect(QRectF(i * (w + gap), height() - h, w, h), 1, 1);
    }
}

// ---- StatusIcon

StatusIcon::StatusIcon(Kind kind, QWidget* parent)
    : QWidget(parent)
    , kind_(kind)
{
    setFixedSize(sizeHint());
    setFocusPolicy(Qt::TabFocus);   // the state can be read without a mouse
}

void StatusIcon::keyPressEvent(QKeyEvent* e)
{
    if (onClick_ && activates(e))
        onClick_();
    else
        QWidget::keyPressEvent(e);
}

void StatusIcon::setState(State s)
{
    if (s == state_)
        return;
    state_ = s;
    update();
}

void StatusIcon::setOnClick(std::function<void()> f)
{
    onClick_ = std::move(f);
    setCursor(onClick_ ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void StatusIcon::mouseReleaseEvent(QMouseEvent* e)
{
    if (onClick_ && e->button() == Qt::LeftButton && rect().contains(e->position().toPoint()))
        onClick_();
    QWidget::mouseReleaseEvent(e);
}

void StatusIcon::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double k = std::min(width() / 32.0, height() / 26.0);
    p.translate((width() - 32 * k) / 2.0, (height() - 26 * k) / 2.0);
    p.scale(k, k);
    paintIcon(p, kind_, state_);
    focusFrame(this, p);
}

namespace {

QColor iconColour(Lamp::State s)
{
    switch (s) {
    case Lamp::State::Off: return {0x7a, 0x72, 0x64};
    case Lamp::State::Ok: return {0x6f, 0xd0, 0x8c};
    case Lamp::State::Warn: return {0xff, 0xb5, 0x47};
    case Lamp::State::Bad: return {0xff, 0x6b, 0x5a};
    case Lamp::State::Tx: return {0xff, 0x4a, 0x3a};
    }
    return {};
}

// A soft halo behind a lit pictogram, like the light around a panel lamp.
void halo(QPainter& p, QPointF c, double r, QColor col, int alpha)
{
    QRadialGradient g(c, r);
    col.setAlpha(alpha);
    g.setColorAt(0, col);
    col.setAlpha(0);
    g.setColorAt(1, col);
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(c, r, r);
}

QPen strokePen(QColor c, double w)
{
    QPen pen(c, w);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    return pen;
}

void paintClock(QPainter& p, QColor c, bool lit)
{
    const QPointF ctr(16, 13);
    if (lit)
        halo(p, ctr, 15, c, 70);
    QColor face = c;
    face.setAlpha(lit ? 40 : 18);
    p.setPen(strokePen(c, 1.8));
    p.setBrush(face);
    p.drawEllipse(ctr, 10, 10);
    // hour ticks: long at 12/3/6/9, dots between
    for (int i = 0; i < 12; ++i) {
        const double a = i * M_PI / 6;
        const QPointF dir(std::sin(a), -std::cos(a));
        if (i % 3 == 0) {
            p.setPen(strokePen(c, 1.4));
            p.drawLine(ctr + dir * 6.6, ctr + dir * 8.4);
        } else {
            p.setPen(strokePen(c, 1.2));
            p.drawPoint(ctr + dir * 7.8);
        }
    }
    // hands at 10:08, the clock-maker's smile
    auto hand = [&](double angleDeg, double len, double w) {
        const double a = angleDeg * M_PI / 180;
        p.setPen(strokePen(c, w));
        p.drawLine(ctr, ctr + QPointF(std::sin(a), -std::cos(a)) * len);
    };
    hand(304, 5.0, 2.0);   // hour
    hand(48, 7.2, 1.4);    // minute
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(ctr, 1.5, 1.5);
}

void paintSpeaker(QPainter& p, QColor c, bool lit, bool sound)
{
    if (lit)
        halo(p, {13, 13}, 15, c, 70);
    QPainterPath body;
    body.moveTo(4, 9.5);
    body.lineTo(9, 9.5);
    body.lineTo(15.5, 4);
    body.lineTo(15.5, 22);
    body.lineTo(9, 16.5);
    body.lineTo(4, 16.5);
    body.closeSubpath();
    p.setPen(strokePen(c, 1.4));
    p.setBrush(c);
    p.drawPath(body);
    p.setBrush(Qt::NoBrush);
    if (sound) {
        p.setPen(strokePen(c, 1.7));
        p.drawArc(QRectF(13.5, 9, 8, 8), -50 * 16, 100 * 16);
        p.drawArc(QRectF(12, 5, 15, 16), -50 * 16, 100 * 16);
        QColor far = c;
        far.setAlpha(170);
        p.setPen(strokePen(far, 1.7));
        p.drawArc(QRectF(10, 1, 21, 24), -48 * 16, 96 * 16);
    } else {
        p.setPen(strokePen(c, 2.0));
        p.drawLine(QPointF(20, 9), QPointF(27, 17));
        p.drawLine(QPointF(27, 9), QPointF(20, 17));
    }
}

void paintTower(QPainter& p, QColor c, bool lit, bool tx)
{
    const QPointF top(16, 6);
    if (tx)
        halo(p, top, 16, c, 90);
    else if (lit)
        halo(p, {16, 15}, 14, c, 55);
    // lattice mast: two legs, cross-bracing, a ball on top
    p.setPen(strokePen(c, 1.6));
    p.setBrush(Qt::NoBrush);
    const QPointF bl(10, 25), br(22, 25), tl(15, 8), tr(17, 8);
    p.drawLine(bl, tl);
    p.drawLine(br, tr);
    p.setPen(strokePen(c, 1.0));
    auto legX = [](double y, bool right) {   // x of a leg at height y
        const double t = (25 - y) / 17.0;
        return right ? 22 - 5 * t : 10 + 5 * t;
    };
    const double ys[] = {25, 19.5, 15, 11.2, 8};
    for (int i = 0; i + 1 < 5; ++i) {
        p.drawLine(QPointF(legX(ys[i], false), ys[i]), QPointF(legX(ys[i + 1], true), ys[i + 1]));
        p.drawLine(QPointF(legX(ys[i], true), ys[i]), QPointF(legX(ys[i + 1], false), ys[i + 1]));
        if (i > 0)
            p.drawLine(QPointF(legX(ys[i], false), ys[i]), QPointF(legX(ys[i], true), ys[i]));
    }
    p.setPen(strokePen(c, 1.6));
    p.drawLine(QPointF(16, 8), QPointF(16, 4.5));
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(top - QPointF(0, 1.8), 2.0, 2.0);
    if (tx) {
        // radio waves either side of the tip
        p.setBrush(Qt::NoBrush);
        const QPointF w = top - QPointF(0, 1.8);
        for (int k = 0; k < 2; ++k) {
            const double r = 5.0 + k * 4.2;
            QColor wc = c;
            wc.setAlpha(k == 0 ? 255 : 180);
            p.setPen(strokePen(wc, 1.6));
            const QRectF box(w.x() - r, w.y() - r, 2 * r, 2 * r);
            p.drawArc(box, -40 * 16, 80 * 16);    // right
            p.drawArc(box, 140 * 16, 80 * 16);    // left
        }
    }
}

void paintCat(QPainter& p, QColor c, bool lit, bool tailUp)
{
    if (lit)
        halo(p, {15, 15}, 15, c, 70);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    // sitting cat seen from the side, facing left
    QPainterPath cat, head;
    cat.addEllipse(QRectF(9, 11, 13, 14));          // body
    head.addEllipse(QRectF(5, 5.5, 10, 9));
    cat = cat.united(head);
    QPainterPath ears;
    ears.moveTo(6, 8);
    ears.lineTo(6.2, 2.2);
    ears.lineTo(9.8, 6);
    ears.closeSubpath();
    ears.moveTo(10.5, 5.8);
    ears.lineTo(13.4, 2.4);
    ears.lineTo(14.6, 8);
    ears.closeSubpath();
    cat = cat.united(ears);
    QPainterPath paws;
    paws.addRoundedRect(QRectF(9.5, 22.5, 5, 3), 1.4, 1.4);
    cat = cat.united(paws);
    QPainterPath eye;   // cut out, so the panel shows through
    eye.addEllipse(QPointF(8.4, 9.6), 1.1, 1.1);
    p.drawPath(cat.subtracted(eye));

    QPainterPath tail;
    if (tailUp) {
        tail.moveTo(20.5, 22);
        tail.cubicTo(27, 21, 28.5, 14, 26.5, 9);
        tail.cubicTo(25.5, 6, 27.5, 3.5, 29.5, 4.5);
    } else {
        tail.moveTo(20.5, 22.5);
        tail.cubicTo(25, 25.5, 28, 25.5, 30, 24);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(strokePen(c, 2.4));
    p.drawPath(tail);
}

} // namespace

void StatusIcon::paintIcon(QPainter& p, Kind kind, State state)
{
    const QColor c = iconColour(state);
    const bool lit = state != State::Off;
    p.save();
    switch (kind) {
    case Kind::Clock: paintClock(p, c, lit); break;
    case Kind::Speaker: paintSpeaker(p, c, lit, state == State::Ok || state == State::Warn); break;
    case Kind::Tower: paintTower(p, c, lit, state == State::Tx); break;
    case Kind::Cat: paintCat(p, c, lit, state == State::Ok); break;
    }
    p.restore();
}
