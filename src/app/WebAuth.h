// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - the web control's password: stored as a salted PBKDF2 hash only.
#pragma once
#include <QString>

namespace webauth {

constexpr int kMinPassword = 8;

QString hashPassword(const QString& password);   // "salt$hash", both hex
bool checkPassword(const QString& password, const QString& stored);
QString randomToken(int bytes);      // hex
QString randomPassword(int length);  // letters and digits without look-alikes

} // namespace webauth
