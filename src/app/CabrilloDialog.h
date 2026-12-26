// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - Cabrillo export of one contest from the log.
#pragma once

#include "core/cabrillo.hpp"

#include <QDialog>

class QComboBox;
class QLineEdit;

class CabrilloDialog : public QDialog {
    Q_OBJECT
public:
    CabrilloDialog(const ft8::AdifLog& log, QWidget* parent = nullptr);
    // The file's text for the fields as they are now.
    QString text(int* skipped = nullptr) const;

private:
    void save();

    const ft8::AdifLog& log_;
    std::vector<ft8::ContestEvent> events_;
    QComboBox* event_;
    QLineEdit* contest_;
    QLineEdit* call_;
    QLineEdit* location_;
    QLineEdit* grid_;
    QComboBox* operator_;
    QComboBox* power_;
    QComboBox* assisted_;
    QLineEdit* name_;
    QLineEdit* club_;
};
