// SPDX-License-Identifier: GPL-3.0-or-later
#include "Faceplate.h"
#include <QMouseEvent>

#include <QFontDatabase>
#include <QPainter>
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

void Lamp::setOnClick(std::function<void()> f)
{
    onClick_ = std::move(f);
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
