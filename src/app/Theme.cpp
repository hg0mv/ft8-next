// SPDX-License-Identifier: GPL-3.0-or-later
#include "Theme.h"

#include <QStyle>
#include <QVariant>
#include <QWidget>

Theme Theme::make(bool dark)
{
    Theme t;
    t.dark = dark;
    if (dark) {
        t.bg = QColor(0x17, 0x19, 0x1f);
        t.surface = QColor(0x1f, 0x22, 0x2a);
        t.surface2 = QColor(0x2a, 0x2e, 0x38);
        t.input = QColor(0x14, 0x16, 0x1b);
        t.border = QColor(0x34, 0x39, 0x45);
        t.text = QColor(0xe4, 0xe6, 0xeb);
        t.muted = QColor(0x8d, 0x94, 0xa3);
        t.accent = QColor(0x3d, 0x8b, 0xf0);
        t.accentText = QColor(0x7f, 0xb6, 0xff);
        t.selection = QColor(0x2b, 0x4a, 0x7a);
        t.ok = QColor(0x6f, 0xd3, 0x8a);
        t.okBg = QColor(0x1d, 0x3b, 0x2a);
        t.bad = QColor(0xff, 0x8a, 0x8a);
        t.badBg = QColor(0x4a, 0x22, 0x26);
        t.warnBg = QColor(0x4a, 0x3a, 0x16);
    } else {
        t.bg = QColor(0xf2, 0xf3, 0xf6);
        t.surface = QColor(0xff, 0xff, 0xff);
        t.surface2 = QColor(0xea, 0xec, 0xf1);
        t.input = QColor(0xff, 0xff, 0xff);
        t.border = QColor(0xd3, 0xd7, 0xdf);
        t.text = QColor(0x1d, 0x20, 0x27);
        t.muted = QColor(0x63, 0x6b, 0x7a);
        t.accent = QColor(0x1f, 0x6f, 0xd6);
        t.accentText = QColor(0x15, 0x5b, 0xb5);
        t.selection = QColor(0xc8, 0xdc, 0xfa);
        t.ok = QColor(0x1d, 0x7a, 0x3a);
        t.okBg = QColor(0xdc, 0xf3, 0xe3);
        t.bad = QColor(0xb4, 0x23, 0x2c);
        t.badBg = QColor(0xfb, 0xe0, 0xe2);
        t.warnBg = QColor(0xfb, 0xee, 0xc8);
    }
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
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 10px; top: 1px; color: @muted; font-weight: 600; }
QWidget#topBar { background: @surface; border: 1px solid @border; border-radius: 10px; }
QLabel#freqLabel { color: @text; }
QLabel#clockLabel { color: @text; font-weight: 600; }
QLabel#nextMsg { color: @accentText; }
QLabel#fieldLabel { color: @muted; }

QPushButton { background: @surface2; color: @text; border: 1px solid @border; border-radius: 7px; padding: 5px 14px; min-height: 18px; }
QPushButton:hover { border-color: @accent; }
QPushButton:pressed { background: @border; }
QPushButton:checked { background: @selection; border-color: @accent; }
QPushButton:disabled { color: @muted; }
QPushButton[role="primary"] { background: @accent; border-color: @accent; color: white; font-weight: 600; }
QPushButton[role="primary"]:hover { background: @accentText; border-color: @accentText; }
QPushButton[role="tx"]:checked { background: #c9373f; border-color: #e0525a; color: white; font-weight: 700; }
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
QProgressBar#slotBar { border: none; border-radius: 2px; background: @surface2; }
QProgressBar#slotBar::chunk { border-radius: 2px; }

QSlider::groove:horizontal { height: 4px; background: @border; border-radius: 2px; }
QSlider::sub-page:horizontal { background: @accent; border-radius: 2px; }
QSlider::handle:horizontal { background: @text; width: 14px; height: 14px; margin: -6px 0; border-radius: 7px; }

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
        {"@surface2", surface2}, {"@surface", surface}, {"@selection", selection}, {"@accentText", accentText},
        {"@accent", accent},     {"@border", border},   {"@input", input},         {"@muted", muted},
        {"@text", text},         {"@okBg", okBg},       {"@ok", ok},               {"@badBg", badBg},
        {"@bad", bad},           {"@bg", bg},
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
