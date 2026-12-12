// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - desktop notifications: freedesktop D-Bus on Linux, a
// notification-area balloon / toast on Windows.
#pragma once

#include <QString>

void desktopNotify(const QString& title, const QString& body);
