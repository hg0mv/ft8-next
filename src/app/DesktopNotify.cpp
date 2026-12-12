// SPDX-License-Identifier: GPL-3.0-or-later
#include "DesktopNotify.h"

#ifdef FT8NEXT_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QStringList>
#include <QVariantMap>

void desktopNotify(const QString& title, const QString& body)
{
    QDBusMessage m = QDBusMessage::createMethodCall("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                                    "org.freedesktop.Notifications", "Notify");
    QVariantMap hints;
    hints["sound-name"] = "message-new-instant";
    hints["category"] = "im.received";
    m << QString("FT-8 Next") << uint(0) << QString("network-wireless") << title << body << QStringList() << hints
      << int(10000);
    QDBusConnection::sessionBus().send(m);
}

#else
#include <QApplication>
#include <QSystemTrayIcon>

void desktopNotify(const QString& title, const QString& body)
{
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return;
    // One icon in the notification area for the program's lifetime; Windows shows
    // the message as a toast in the Action Center.
    static QSystemTrayIcon* tray = nullptr;
    if (!tray) {
        tray = new QSystemTrayIcon(QApplication::windowIcon(), qApp);
        tray->setToolTip(QStringLiteral("FT-8 Next"));
        tray->show();
    }
    tray->showMessage(title, body, QSystemTrayIcon::Information, 10000);
}
#endif
