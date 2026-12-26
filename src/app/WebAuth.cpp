// SPDX-License-Identifier: GPL-3.0-or-later
#include "WebAuth.h"

#include <QCryptographicHash>
#include <QList>
#include <QPasswordDigestor>
#include <QRandomGenerator>

namespace {

QByteArray randomBytes(int n)
{
    QByteArray b(n, 0);
    for (auto& c : b)
        c = static_cast<char>(QRandomGenerator::system()->bounded(256));
    return b;
}

QByteArray derive(const QString& password, const QByteArray& salt)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, password.toUtf8(), salt, 100000, 32);
}

} // namespace

namespace webauth {

QString hashPassword(const QString& password)
{
    const QByteArray salt = randomBytes(16);
    return QString::fromLatin1(salt.toHex() + '$' + derive(password, salt).toHex());
}

bool checkPassword(const QString& password, const QString& stored)
{
    const QList<QByteArray> parts = stored.toLatin1().split('$');
    if (parts.size() != 2 || parts[0].isEmpty())
        return false;
    const QByteArray want = QByteArray::fromHex(parts[1]);
    const QByteArray got = derive(password, QByteArray::fromHex(parts[0]));
    if (want.size() != got.size())
        return false;
    // Same time whatever the first wrong byte is.
    unsigned char diff = 0;
    for (qsizetype i = 0; i < got.size(); ++i)
        diff |= static_cast<unsigned char>(got[i] ^ want[i]);
    return diff == 0;
}

QString randomToken(int bytes) { return QString::fromLatin1(randomBytes(bytes).toHex()); }

QString randomPassword(int length)
{
    static const char alphabet[] = "abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    QString out;
    for (int i = 0; i < length; ++i)
        out += QLatin1Char(alphabet[QRandomGenerator::system()->bounded(int(sizeof alphabet) - 1)]);
    return out;
}

} // namespace webauth
