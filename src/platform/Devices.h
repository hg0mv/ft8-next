// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - serial ports and USB locations of devices on this platform:
// /dev/serial/by-id and sysfs on Linux, SetupAPI / Configuration Manager and
// the WASAPI device topology on Windows.
#pragma once

#include <QString>
#include <QVector>

#include "core/usbtopo.hpp"

struct AudioDevice;

struct SerialPortInfo {
    QString stablePath;   // Linux: /dev/serial/by-id/... (survives re-plugging); Windows: COM3
    QString devicePath;   // Linux: the /dev/ttyUSB0 it points to now; Windows: COM3
    QString label;
};

QVector<SerialPortInfo> listSerialPorts();

// Where a serial port or a sound card is plugged in; invalid when it is not a USB device.
ft8::UsbLocation usbLocationOfSerialPort(const QString& port);
ft8::UsbLocation usbLocationOfAudioDevice(const AudioDevice& device);
