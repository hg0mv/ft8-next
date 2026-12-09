// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QTranslator>

// Hungarian is the source language of the UI. Other languages are plain JSON
// maps (source text -> translation) in :/i18n/<code>.json, so translating
// needs no Qt Linguist tooling; the context of a tr() call is ignored.
class JsonTranslator : public QTranslator {
public:
    bool loadLanguage(const QString& code);
    bool isEmpty() const override { return map_.isEmpty(); }
    QString translate(const char* context, const char* sourceText, const char* disambiguation = nullptr,
                      int n = -1) const override;

private:
    QHash<QString, QString> map_;
};

namespace i18n {
// Language codes the UI ships, in the order the settings list them.
QStringList languages();
// Native name of a language, e.g. "Deutsch".
QString nativeName(const QString& code);
// The language to use for a setting: "" means the system language if it is
// one of ours, else English.
QString resolve(const QString& setting);
// Installs the translators for the resolved language on the application.
void install(const QString& setting);
} // namespace i18n
