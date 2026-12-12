// SPDX-License-Identifier: GPL-3.0-or-later
#include "SerialLine.h"

#include <QFileInfo>
#include <QRegularExpression>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

bool isSerialPortName(const QString& port)
{
    const QString p = port.trimmed();
#ifdef Q_OS_WIN
    static const QRegularExpression com(QStringLiteral("^(\\\\\\\\\\.\\\\)?COM\\d+$"), QRegularExpression::CaseInsensitiveOption);
    return com.match(p).hasMatch();
#else
    return p.startsWith(QLatin1String("/dev/"));
#endif
}

QString serialPortShortName(const QString& port)
{
#ifdef Q_OS_WIN
    QString p = port.trimmed();
    if (p.startsWith(QLatin1String("\\\\.\\")))
        p = p.mid(4);
    return p.toUpper();
#else
    return QFileInfo(port).fileName();
#endif
}

#ifdef Q_OS_WIN

static QString windowsError(DWORD code)
{
    wchar_t* buf = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                   nullptr, code, 0, reinterpret_cast<wchar_t*>(&buf), 0, nullptr);
    QString s = n && buf ? QString::fromWCharArray(buf, static_cast<int>(n)).trimmed() : QString::number(code);
    if (buf)
        LocalFree(buf);
    return s;
}

bool SerialLine::open(const QString& port)
{
    close();
    // COM10 and above only open with the device namespace prefix; it works for COM1-9 too.
    const QString path = QStringLiteral("\\\\.\\") + serialPortShortName(port);
    HANDLE h = CreateFileW(reinterpret_cast<const wchar_t*>(path.utf16()), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        error_ = windowsError(GetLastError());
        return false;
    }
    // Hand the lines over to EscapeCommFunction: no automatic DTR/RTS handshake.
    DCB dcb{};
    dcb.DCBlength = sizeof dcb;
    if (GetCommState(h, &dcb)) {
        dcb.fDtrControl = DTR_CONTROL_DISABLE;
        dcb.fRtsControl = RTS_CONTROL_DISABLE;
        dcb.fOutxCtsFlow = FALSE;
        dcb.fOutxDsrFlow = FALSE;
        SetCommState(h, &dcb);
    }
    handle_ = h;
    error_.clear();
    return true;
}

void SerialLine::close()
{
    if (handle_) {
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
}

bool SerialLine::isOpen() const { return handle_ != nullptr; }

bool SerialLine::set(Line line, bool on)
{
    if (!handle_)
        return false;
    const DWORD fn = line == Rts ? (on ? SETRTS : CLRRTS) : (on ? SETDTR : CLRDTR);
    if (EscapeCommFunction(static_cast<HANDLE>(handle_), fn))
        return true;
    error_ = windowsError(GetLastError());
    return false;
}

#else

bool SerialLine::open(const QString& port)
{
    close();
    const int fd = ::open(port.toLocal8Bit().constData(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        error_ = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    fd_ = fd;
    error_.clear();
    return true;
}

void SerialLine::close()
{
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

bool SerialLine::isOpen() const { return fd_ >= 0; }

bool SerialLine::set(Line line, bool on)
{
    if (fd_ < 0)
        return false;
    int bit = line == Rts ? TIOCM_RTS : TIOCM_DTR;
    if (::ioctl(fd_, on ? TIOCMBIS : TIOCMBIC, &bit) == 0)
        return true;
    error_ = QString::fromLocal8Bit(std::strerror(errno));
    return false;
}

#endif
