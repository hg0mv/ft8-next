// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - CAT control and PTT through libhamlib, run on a worker thread
// so a slow or unplugged radio never freezes the user interface.
#pragma once

#include <QObject>
#include <QString>
#include <QThread>
#include <QTimer>
#include <QVector>

struct RigModel {
    int id = 0;
    QString name;   // "Icom IC-7300"
};

struct SerialPortInfo {
    QString stablePath;   // /dev/serial/by-id/... (survives reboots and re-plugging)
    QString devicePath;   // /dev/ttyUSB0 it currently points to
    QString label;
};

struct RigSettings {
    int model = 0;               // 0 = no rig control
    QString port;                // serial path, or host:port for rigctld (model 2)
    int baud = 0;                // 0 = backend default
    QString pttMethod = "CAT";   // CAT, RTS, DTR, VOX
    QString pttPort;             // empty = same as CAT port
};

class RigWorker;

class RigControl : public QObject {
    Q_OBJECT
public:
    explicit RigControl(QObject* parent = nullptr);
    ~RigControl() override;

    static QVector<RigModel> models();
    static QVector<SerialPortInfo> serialPorts();

    void open(const RigSettings& s);
    void close();
    void setFrequency(double hz);
    void setPtt(bool on);

    bool isOpen() const { return open_; }
    double frequency() const { return freq_; }

signals:
    void statusChanged(bool open, const QString& message);
    void frequencyChanged(double hz);
    void pttChanged(bool on);

    // internal (to worker)
    void doOpen(const RigSettings& s);
    void doClose();
    void doSetFrequency(double hz);
    void doSetPtt(bool on);

private:
    QThread thread_;
    RigWorker* worker_ = nullptr;
    bool open_ = false;
    double freq_ = 0;
};
