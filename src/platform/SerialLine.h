// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - the RTS and DTR lines of a serial port, for PTT without CAT
// (POSIX tty ioctls on Linux, EscapeCommFunction on Windows), and the names
// serial ports go by on each platform.
#pragma once

#include <QString>

// A serial device rather than a rigctld host:port: /dev/ttyUSB0, /dev/serial/by-id/..., COM3, \\.\COM12.
bool isSerialPortName(const QString& port);
// Short name for messages: ttyUSB0, COM3.
QString serialPortShortName(const QString& port);

class SerialLine {
public:
    enum Line { Rts, Dtr };

    SerialLine() = default;
    ~SerialLine() { close(); }
    SerialLine(const SerialLine&) = delete;
    SerialLine& operator=(const SerialLine&) = delete;

    // Opens the port without touching its data settings. On failure lastError() says why.
    bool open(const QString& port);
    void close();
    bool isOpen() const;
    bool set(Line line, bool on);
    QString lastError() const { return error_; }

private:
#ifdef Q_OS_WIN
    void* handle_ = nullptr;
#else
    int fd_ = -1;
#endif
    QString error_;
};
