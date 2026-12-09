// SPDX-License-Identifier: GPL-3.0-or-later
#include "Theme.h"

#include <QStyle>
#include <QVariant>
#include <QWidget>

Theme Theme::make(bool dark)
{
    Theme t;
    t.dark = dark;
    // "Faceplate" look: graphite panels with an amber LCD, like a radio's front.
    if (dark) {
        t.bg = QColor(0x12, 0x14, 0x13);
        t.surface = QColor(0x17, 0x19, 0x17);
        t.surface2 = QColor(0x22, 0x25, 0x22);
        t.plate = QColor(0x1b, 0x1e, 0x1c);
        t.input = QColor(0x0f, 0x11, 0x10);
        t.border = QColor(0x2f, 0x33, 0x30);
        t.text = QColor(0xe2, 0xdd, 0xce);
        t.muted = QColor(0x9a, 0x94, 0x84);
        t.accent = QColor(0xff, 0xb5, 0x47);
        t.accentText = QColor(0xff, 0xc9, 0x76);
        t.accentBg = QColor(0x2e, 0x25, 0x14);
        t.selection = QColor(0x3d, 0x32, 0x1c);
        t.ok = QColor(0x6f, 0xd0, 0x8c);
        t.okBg = QColor(0x18, 0x2e, 0x20);
        t.bad = QColor(0xff, 0x8a, 0x7a);
        t.badBg = QColor(0x40, 0x1c, 0x18);
        t.warnBg = QColor(0x3e, 0x30, 0x14);
    } else {
        t.bg = QColor(0xe6, 0xe3, 0xda);
        t.surface = QColor(0xf6, 0xf4, 0xee);
        t.surface2 = QColor(0xeb, 0xe8, 0xdf);
        t.plate = QColor(0xf0, 0xed, 0xe5);
        t.input = QColor(0xff, 0xfd, 0xf8);
        t.border = QColor(0xcc, 0xc6, 0xb8);
        t.text = QColor(0x1f, 0x1e, 0x1a);
        t.muted = QColor(0x66, 0x60, 0x52);
        t.accent = QColor(0xa8, 0x5a, 0x00);
        t.accentText = QColor(0x8a, 0x48, 0x00);
        t.accentBg = QColor(0xf8, 0xe6, 0xc6);
        t.selection = QColor(0xf3, 0xdd, 0xb4);
        t.ok = QColor(0x1d, 0x6e, 0x3a);
        t.okBg = QColor(0xdc, 0xef, 0xdf);
        t.bad = QColor(0xb0, 0x2a, 0x20);
        t.badBg = QColor(0xf8, 0xdc, 0xd6);
        t.warnBg = QColor(0xf8, 0xea, 0xc8);
    }
    // The LCD stays dark in both themes, like the display of a real radio.
    t.lcdBg = QColor(0x0b, 0x0d, 0x0b);
    t.lcdText = QColor(0xff, 0xb5, 0x47);
    t.lcdClock = QColor(0xe8, 0xdc, 0xc0);
    t.lcdDim = QColor(0x8a, 0x77, 0x4c);
    return t;
}

QPalette Theme::palette() const
{
    QPalette p;
    p.setColor(QPalette::Window, bg);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, input);
    p.setColor(QPalette::AlternateBase, surface2);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, surface2);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::ToolTipBase, surface2);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, muted);
    p.setColor(QPalette::Link, accentText);
    p.setColor(QPalette::Disabled, QPalette::Text, muted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, muted);
    p.setColor(QPalette::Disabled, QPalette::WindowText, muted);
    return p;
}

QString Theme::styleSheet() const
{
    auto c = [](const QColor& x) { return x.name(); };
    QString s = R"(
QMainWindow, QDialog { background: @bg; }
QMenuBar { background: @bg; padding: 2px 4px; }
QMenuBar::item { padding: 4px 10px; border-radius: 6px; }
QMenuBar::item:selected { background: @surface2; }
QMenu { background: @surface; border: 1px solid @border; border-radius: 8px; padding: 4px; }
QMenu::item { padding: 5px 22px 5px 14px; border-radius: 5px; }
QMenu::item:selected { background: @selection; }
QMenu::separator { height: 1px; background: @border; margin: 4px 8px; }
QToolTip { background: @surface2; color: @text; border: 1px solid @border; border-radius: 6px; padding: 5px 8px; }

QGroupBox { background: @surface; border: 1px solid @border; border-radius: 10px; margin-top: 18px; padding: 8px 6px 6px 6px; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 12px; top: 1px; color: @muted; font-weight: 600; }
QWidget#topBar { background: transparent; }
QFrame#plate { background: @plate; border: 1px solid @border; border-radius: 10px; }
QFrame#lcd { background: @lcdBg; border: 1px solid @border; border-radius: 10px; }
QFrame#lcd QLabel { background: transparent; }
QLabel#lcdFreq { color: @lcdText; }
QLabel#lcdClock { color: @lcdClock; }
QLabel#lcdSmall { color: @lcdDim; }
QFrame#lcdLine { background: #2a2a24; }
QLabel#caption { color: @muted; }
QLabel#dxCall { color: @text; }
QFrame#lcd QLabel#nextMsg { color: @lcdText; }
QLabel#nextMsg { color: @accentText; }
QLabel#fieldLabel { color: @muted; }

QPushButton { background: @surface2; color: @text; border: 1px solid @border; border-radius: 7px; padding: 5px 14px; min-height: 18px; }
QPushButton:hover { border-color: @accent; }
QPushButton:pressed { background: @border; }
QPushButton:checked { background: @selection; border-color: @accent; }
QPushButton:disabled { color: @muted; }
QPushButton[role="primary"] { background: @accentBg; border-color: @accent; color: @accentText; font-weight: 600; }
QPushButton[role="primary"]:hover { background: @selection; }
QPushButton[role="tx"] { background: #2c1613; border: 1px solid #6e2b24; color: #f2c6bf; font-weight: 700; padding: 8px 18px; border-bottom: 3px solid #1e0d0b; }
QPushButton[role="tx"]:hover { border-color: #ff6b5a; border-bottom-color: #1e0d0b; }
QPushButton[role="tx"]:checked { background: #c4362b; border-color: #ff6b5a; border-bottom-color: #7a1d15; color: white; }
QPushButton[seg="true"] { background: @input; color: @muted; min-width: 34px; padding: 5px 12px; font-weight: 600; }
QPushButton[seg="true"]:checked { background: @accentBg; border-color: @accent; color: @accent; }
QPushButton[role="danger"] { color: @bad; }
QPushButton[role="danger"]:hover { border-color: @bad; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox { background: @input; color: @text; border: 1px solid @border; border-radius: 7px; padding: 4px 8px; min-height: 18px; selection-background-color: @accent; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border-color: @accent; }
QComboBox QAbstractItemView { background: @surface; border: 1px solid @border; selection-background-color: @selection; outline: 0; }
QComboBox::drop-down { border: none; width: 22px; }
QComboBox::down-arrow { image: url(:/ui/down.png); width: 11px; height: 11px; }
QSpinBox::up-button, QDoubleSpinBox::up-button { subcontrol-origin: border; subcontrol-position: top right; width: 20px; border: none; background: transparent; }
QSpinBox::down-button, QDoubleSpinBox::down-button { subcontrol-origin: border; subcontrol-position: bottom right; width: 20px; border: none; background: transparent; }
QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { image: url(:/ui/up.png); width: 10px; height: 10px; }
QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { image: url(:/ui/down.png); width: 10px; height: 10px; }
QSpinBox[state="bad"] { color: @bad; border-color: @bad; font-weight: 700; }

QTableView { background: @input; border: 1px solid @border; border-radius: 8px; gridline-color: transparent; selection-background-color: @selection; selection-color: @text; outline: 0; }
QTableView::item { padding: 0 4px; }
QHeaderView { background: transparent; }
QHeaderView::section { background: @surface; color: @muted; border: none; border-bottom: 1px solid @border; padding: 4px 6px; font-weight: 600; }
QTableCornerButton::section { background: @surface; border: none; }

QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle { background: @border; border-radius: 4px; min-height: 28px; min-width: 28px; }
QScrollBar::handle:hover { background: @muted; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QProgressBar { background: @input; border: 1px solid @border; border-radius: 5px; color: @text; text-align: center; }
QProgressBar::chunk { background: @accent; border-radius: 4px; }
QProgressBar#slotBar { border: none; border-radius: 3px; background: #1f1b12; }
QProgressBar#slotBar::chunk { border-radius: 3px; background: @lcdText; }

QSlider::groove:horizontal { height: 4px; background: @border; border-radius: 2px; }
QSlider::sub-page:horizontal { background: @accent; border-radius: 2px; }
QSlider::handle:horizontal { background: @accent; border: 2px solid @bg; width: 14px; height: 14px; margin: -7px 0; border-radius: 9px; }

QCheckBox, QRadioButton { spacing: 8px; }
QCheckBox::indicator { width: 15px; height: 15px; border: 1px solid @muted; border-radius: 4px; background: @input; }
QCheckBox::indicator:hover, QRadioButton::indicator:hover { border-color: @accent; }
QCheckBox::indicator:checked { background: @accent; border-color: @accent; image: url(:/ui/check.png); }
QRadioButton::indicator { width: 15px; height: 15px; border: 1px solid @muted; border-radius: 8px; background: @input; }
QRadioButton::indicator:checked { border-color: @accent; background: qradialgradient(cx:0.5, cy:0.5, radius:0.5, fx:0.5, fy:0.5, stop:0 @accent, stop:0.45 @accent, stop:0.55 @input, stop:1 @input); }

QLabel[chip="true"] { background: @surface2; color: @muted; border-radius: 10px; padding: 2px 10px; }
QLabel[chip="true"][state="ok"] { background: @okBg; color: @ok; }
QLabel[chip="true"][state="bad"] { background: @badBg; color: @bad; font-weight: 700; }

QStatusBar { background: @surface; color: @muted; border-top: 1px solid @border; }
QStatusBar::item { border: none; }
QSplitter::handle { background: transparent; }
QSplitter::handle:hover { background: @border; }
QTabWidget::pane { border: 1px solid @border; border-radius: 8px; background: @surface; top: -1px; }
QTabBar::tab { background: transparent; color: @muted; padding: 6px 14px; border-bottom: 2px solid transparent; }
QTabBar::tab:selected { color: @text; border-bottom-color: @accent; }
)";
    const std::pair<const char*, QColor> vars[] = {
        {"@accentBg", accentBg}, {"@surface2", surface2}, {"@surface", surface}, {"@selection", selection}, {"@accentText", accentText},
        {"@accent", accent},     {"@border", border},   {"@input", input},         {"@muted", muted},
        {"@text", text},         {"@okBg", okBg},       {"@ok", ok},               {"@badBg", badBg},
        {"@bad", bad},           {"@bg", bg},           {"@plate", plate},         {"@lcdBg", lcdBg},
        {"@lcdText", lcdText},   {"@lcdClock", lcdClock}, {"@lcdDim", lcdDim},
    };
    for (const auto& [k, v] : vars)
        s.replace(k, c(v));
    return s;
}

void setStyleState(QWidget* w, const char* property, const QString& value)
{
    if (w->property(property).toString() == value)
        return;
    w->setProperty(property, value);
    w->style()->unpolish(w);
    w->style()->polish(w);
    w->update();
}
