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

#include "platform/Devices.h"

struct RigModel {
    int id = 0;
    QString name;   // "Icom IC-7300"
};


struct RigSettings {
    int model = 0;               // 0 = no rig control
    bool catEnabled = true;      // off: no CAT at all (model kept), PTT through a serial line or VOX
    QString port;                // serial path, or host:port for rigctld (model 2)
    int baud = 0;                // 0 = backend default
    QString pttMethod = "CAT";   // CAT, RTS, DTR, VOX
    QString pttPort;             // empty = same as CAT port
    // Manual serial line settings. 0 / empty = the Hamlib backend's default for the rig.
    int dataBits = 0;            // 7 or 8
    int stopBits = 0;            // 1 or 2
    QString parity;              // None, Even, Odd
    QString handshake;           // None, XONXOFF, Hardware
    QString dtrState;            // ON, OFF (empty = leave as the backend sets it)
    QString rtsState;            // ON, OFF
    int writeDelayMs = 0;        // pause after each CAT command (old or slow rigs)
    QString civAddress;          // Icom CI-V address in hex, e.g. 94 (empty = model default)
    int pollMs = 1000;           // how often the frequency and mode are read back
    QString modeControl = "DATA";   // DATA (DATA-U, else USB), USB, NONE (leave the mode alone)

    bool operator==(const RigSettings& o) const
    {
        return model == o.model && catEnabled == o.catEnabled && port == o.port && baud == o.baud && pttMethod == o.pttMethod &&
               pttPort == o.pttPort && dataBits == o.dataBits && stopBits == o.stopBits && parity == o.parity &&
               handshake == o.handshake && dtrState == o.dtrState && rtsState == o.rtsState &&
               writeDelayMs == o.writeDelayMs && civAddress == o.civAddress && pollMs == o.pollMs &&
               modeControl == o.modeControl;
    }
    // Something should be open: CAT, or a serial line for PTT.
    bool inUse() const { return (catEnabled && model > 0) || pttMethod == "RTS" || pttMethod == "DTR"; }
    bool operator!=(const RigSettings& o) const { return !(*this == o); }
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
    // One reading of ALC and power (watts), for the status key.
    void readMetersOnce();

    bool isOpen() const { return open_; }
    double frequency() const { return freq_; }

signals:
    void statusChanged(bool open, const QString& message);
    void frequencyChanged(double hz);
    void pttChanged(bool on);
    void metersRead(const RigMeters& m);
    // Something went wrong; `always`: tell it even if it was just told (PTT).
    void problem(const QString& message, bool always);

    // internal (to worker)
    void doOpen(const RigSettings& s);
    void doClose();
    void doSetFrequency(double hz);
    void doSetPtt(bool on);
    void doSetMetering(bool on);
    void doReadMeters();

private:
    QThread thread_;
    RigWorker* worker_ = nullptr;
    bool open_ = false;
    double freq_ = 0;
};
