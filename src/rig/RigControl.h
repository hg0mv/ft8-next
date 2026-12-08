// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - CAT control and PTT through libhamlib, run on a worker thread
// so a slow or unplugged radio never freezes the user interface.
#pragma once

#include <QObject>
#include <QString>
#include <QThread>
#include <QTimer>
#include <QVector>
#include <QtNumeric>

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

// Transmit meters read back from the radio. NaN = the rig does not report it.
struct RigMeters {
    double alc = qQNaN();     // 0..1
    double power = qQNaN();   // relative 0..1 of the rig's maximum
    double watts = qQNaN();
    double swr = qQNaN();
    double setWatts = qQNaN();   // power the rig is set to (its RF power control)
};
Q_DECLARE_METATYPE(RigMeters)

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
    // Read ALC / power / SWR about four times a second while on (for the TX level wizard).
    void setMetering(bool on);

    bool isOpen() const { return open_; }
    double frequency() const { return freq_; }

signals:
    void statusChanged(bool open, const QString& message);
    void frequencyChanged(double hz);
    void pttChanged(bool on);
    void metersRead(const RigMeters& m);

    // internal (to worker)
    void doOpen(const RigSettings& s);
    void doClose();
    void doSetFrequency(double hz);
    void doSetPtt(bool on);
    void doSetMetering(bool on);

private:
    QThread thread_;
    RigWorker* worker_ = nullptr;
    bool open_ = false;
    double freq_ = 0;
};
