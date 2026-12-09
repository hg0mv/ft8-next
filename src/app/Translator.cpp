// SPDX-License-Identifier: GPL-3.0-or-later
#include "Translator.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QLocale>

bool JsonTranslator::loadLanguage(const QString& code)
{
    QFile f(":/i18n/" + code + ".json");
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    map_.clear();
    for (auto it = o.begin(); it != o.end(); ++it) {
        const QString t = it.value().toString();
        if (!t.isEmpty())
            map_.insert(it.key(), t);
    }
    return !map_.isEmpty();
}

QString JsonTranslator::translate(const char*, const char* sourceText, const char*, int n) const
{
    if (!sourceText)
        return {};
    auto it = map_.constFind(QString::fromUtf8(sourceText));
    if (it == map_.constEnd())
        return {};
    QString t = *it;
    if (n >= 0)
        t.replace("%n", QString::number(n));
    return t;
}

namespace i18n {

QStringList languages() { return {"en", "hu", "de", "fr", "es"}; }

QString nativeName(const QString& code)
{
    if (code == "en") return "English";
    if (code == "hu") return "Magyar";
    if (code == "de") return "Deutsch";
    if (code == "fr") return "Français";
    if (code == "es") return "Español";
    return code;
}

QString resolve(const QString& setting)
{
    if (languages().contains(setting))
        return setting;
    // The first of the user's preferred languages that we have.
    for (const QString& ui : QLocale::system().uiLanguages()) {
        const QString code = ui.section('-', 0, 0).section('_', 0, 0).toLower();
        if (languages().contains(code))
            return code;
    }
    return "en";
}

void install(const QString& setting)
{
    const QString code = resolve(setting);
    QLocale::setDefault(QLocale(code));
    if (code == "hu") {
        // Source language: only Qt's own dialogs need translating.
    } else {
        auto* t = new JsonTranslator;
        if (t->loadLanguage(code))
            QCoreApplication::installTranslator(t);
        else
            delete t;
    }
    // Qt's standard buttons and dialogs (OK, Cancel, file dialog), if installed.
    auto* qt = new QTranslator(qApp);
    if (qt->load("qtbase_" + code, QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        QCoreApplication::installTranslator(qt);
    else
        delete qt;
}

} // namespace i18n
