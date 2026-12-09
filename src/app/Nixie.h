// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - a row of painted Nixie tubes for the dial frequency and the
// UTC clock. Digits are drawn as glowing wire cathodes (no font needed),
// with the unlit cathodes faintly visible behind them, a hex anode mesh and
// a glass envelope. '.' lights the decimal point of the tube before it,
// ':' is drawn as a pair of small neon lamps between tubes.
#pragma once
#include <QColor>
#include <QString>
#include <QWidget>

class NixieDisplay : public QWidget {
public:
    // tubeHeight: height of one tube in pixels (the widget is that tall).
    explicit NixieDisplay(int tubeHeight, QWidget* parent = nullptr);
    void setText(const QString& text);
    QString text() const { return text_; }
    void setTubeHeight(int h);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    struct Cell {
        enum Kind { Digit, Colon, Blank } kind;
        int digit = -1;
        bool dp = false;
    };
    QList<Cell> cells() const;
    double tubeWidth() const { return h_ * 0.62; }
    double colonWidth() const { return h_ * 0.22; }
    double gap() const { return h_ * 0.06; }

    QString text_;
    int h_;
};
