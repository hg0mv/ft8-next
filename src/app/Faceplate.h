// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - "faceplate" look: small painted widgets that make the main
// window read like a radio's front panel (lamps, LED bars, logo mark).
#pragma once
#include <QColor>
#include <QStringList>
#include <QWidget>
#include <functional>

namespace faceplate {
// The bundled display font (Share Tech Mono); falls back to monospace.
QString lcdFamily();
void loadFonts();
// Upper-case, letter-spaced caption font for panel labels.
QFont captionFont(const QFont& base);
} // namespace faceplate

// A round indicator lamp with a caption: off, ok (green), warn (amber), bad (red), tx (red, glowing).
class Lamp : public QWidget {
public:
    enum class State { Off, Ok, Warn, Bad, Tx };
    explicit Lamp(const QString& caption, QWidget* parent = nullptr);
    void setState(State s);
    State state() const { return state_; }
    QSize sizeHint() const override;
    // Makes the lamp a button (pointing-hand cursor, called on click).
    void setOnClick(std::function<void()> f);

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;

private:
    QString caption_;
    std::function<void()> onClick_;
    State state_ = State::Off;
};

// A small painted status pictogram for the front panel, in place of a captioned lamp.
// Clock: an analogue clock face; Speaker: a loudspeaker (sound waves when it works);
// Tower: a lattice mast (green while receiving, red with radio waves while transmitting); Cat: a sitting cat
// whose tail is up while CAT is connected and down when it is not.
// The same states as Lamp; Off draws the pictogram unlit.
class StatusIcon : public QWidget {
public:
    enum class Kind { Clock, Speaker, Tower, Cat };
    using State = Lamp::State;
    explicit StatusIcon(Kind kind, QWidget* parent = nullptr);
    void setState(State s);
    State state() const { return state_; }
    QSize sizeHint() const override { return {40, 32}; }
    QSize minimumSizeHint() const override { return sizeHint(); }
    void setOnClick(std::function<void()> f);
    // Tooltip and screen reader name are the same sentence.
    void setStatusText(const QString& text)
    {
        setToolTip(text);
        setAccessibleName(text);
    }
    // Paints the pictogram into a 32x26 logical box (used by the widget and for previews).
    static void paintIcon(QPainter& p, Kind kind, State state);

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;

private:
    Kind kind_;
    State state_ = State::Off;
    std::function<void()> onClick_;
};

// A row of LED segments, e.g. for the input level: value in [0,1].
class SegmentMeter : public QWidget {
public:
    explicit SegmentMeter(int segments = 20, QWidget* parent = nullptr);
    void setValue(double v);
    void setColours(QColor low, QColor high, QColor off);
    QSize sizeHint() const override { return {160, 10}; }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    int n_;
    double v_ = 0;
    QColor low_ {0x6f, 0xd0, 0x8c}, high_ {0xff, 0xb5, 0x47}, off_ {0x2a, 0x2d, 0x29};
};

// The QSO sequence as a row of lit bars: done steps green, current amber.
class StepLeds : public QWidget {
public:
    explicit StepLeds(const QStringList& labels, QWidget* parent = nullptr);
    void setProgress(int done, int current);   // current = -1: none
    void setColours(QColor done, QColor current, QColor off, QColor text, QColor dim);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QStringList labels_;
    int done_ = 0, current_ = -1;
    QColor doneC_ {0x6f, 0xd0, 0x8c}, curC_ {0xff, 0xb5, 0x47}, offC_ {0x2a, 0x2d, 0x29}, text_ {0xd8, 0xd3, 0xc4},
        dim_ {0x5a, 0x5a, 0x50};
};

// The FT-8 Next mark: the FT8 Costas sync pattern as seven bars.
class LogoMark : public QWidget {
public:
    explicit LogoMark(QWidget* parent = nullptr);
    void setColour(QColor c);
    QSize sizeHint() const override { return {56, 24}; }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QColor c_ {0xff, 0xb5, 0x47};
};
