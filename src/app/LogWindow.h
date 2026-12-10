// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - log window: the ADIF log as a table to search, edit and
// clean up, saved back to the same file.
#pragma once

#include "core/adif.hpp"

#include <QDialog>
#include <QWidget>

class LogModel;
class LogFilterModel;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableView;
class QTableWidget;
class Lamp;

namespace ft8 {
class CtyDatabase;
}

class LogWindow : public QWidget {
    Q_OBJECT
public:
    LogWindow(const QString& path, const ft8::CtyDatabase* cty, QWidget* parent = nullptr);

    bool isModified() const { return modified_; }
    void setTableFont(const QFont& f);
    // The program appended QSOs to the file: show them too.
    void refreshFromFile();
    // Ask about unsaved changes; false if the user cancelled.
    bool confirmClose();

signals:
    // The file on disk changed (saved edits).
    void logSaved();

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    void load();
    bool save();
    void revert();
    void deleteSelected();
    void editSelected();
    void setModified(bool on);
    void updateStats();
    void fillFilterLists();
    QList<int> selectedSourceRows() const;
    // Records the file gained since we last read or wrote it.
    std::vector<ft8::AdifQso> newRecordsInFile(bool* readOk);

    QString path_;
    LogModel* model_;
    LogFilterModel* proxy_;
    size_t fileCount_ = 0;     // records in the file when last read/written
    bool modified_ = false;
    bool backedUp_ = false;
    bool headerRestored_ = false;   // column widths the user set last time

    QTableView* view_;
    QLineEdit* search_;
    QComboBox* band_;
    QComboBox* mode_;
    QComboBox* period_;
    QLabel* qsoCount_;
    QLabel* dxccCount_;
    QLabel* bandCount_;
    QLabel* shownLabel_;
    QLabel* status_;
    Lamp* modLamp_;
    QPushButton* saveBtn_;
    QPushButton* revertBtn_;
    QPushButton* editBtn_;
    QPushButton* deleteBtn_;
};

// Every field of one QSO, including the ones the table does not show.
class QsoEditDialog : public QDialog {
    Q_OBJECT
public:
    QsoEditDialog(const ft8::AdifQso& q, QWidget* parent = nullptr);
    ft8::AdifQso result() const;

private:
    void accept() override;
    QTableWidget* table_;
    ft8::AdifQso orig_;
};
