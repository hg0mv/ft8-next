// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - keeps a local copy of the LoTW user list, fetched weekly.
#pragma once
#include "core/lotwusers.hpp"
#include <QObject>
#include <QTimer>

class QNetworkAccessManager;

class LotwUserList : public QObject {
    Q_OBJECT
public:
    explicit LotwUserList(QObject* parent = nullptr);
    // Off: nothing is loaded or downloaded, and lastUpload() is empty.
    void setEnabled(bool on);
    QString lastUpload(const std::string& call) const { return QString::fromStdString(users_.lastUpload(call)); }

signals:
    void changed();

private:
    int parse(const QByteArray& csv, ft8::LotwUsers& into) const;
    void refresh();   // download if the local copy is missing or a week old

    QNetworkAccessManager* net_;
    QTimer timer_;
    ft8::LotwUsers users_;
    QString path_;
    bool enabled_ = false;
    bool busy_ = false;
};
