// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - application look: palette and style sheet.
#pragma once
#include <QColor>
#include <QPalette>
#include <QString>

class QWidget;

struct Theme {
    bool dark = true;
    QColor bg, surface, surface2, input, border, text, muted, accent, accentText, selection;
    QColor ok, okBg, bad, badBg, warnBg;
    // Faceplate: panel blocks, and the always-dark LCD with its amber digits.
    QColor plate, lcdBg, lcdText, lcdClock, lcdDim, accentBg;

    static Theme make(bool dark);
    QPalette palette() const;
    QString styleSheet() const;
};

// Set a style-sheet state property (e.g. "ok", "bad", "") and re-polish.
void setStyleState(QWidget* w, const char* property, const QString& value);
