// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - native FT8 for Linux.
#include "AppSettings.h"
#include "Faceplate.h"
#include "MainWindow.h"
#include "Translator.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char** argv)
{
    // Exact fractional scaling (e.g. 125 %, 150 %) instead of rounding to whole factors.
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    QApplication::setOrganizationName("ft8next");
    QApplication::setApplicationName("FT-8 Next");
    QApplication::setApplicationVersion(FT8NEXT_VERSION);
    QApplication::setDesktopFileName("io.github.hg0mv.FT8Next");

    faceplate::loadFonts();
    {
        AppSettings s;
        s.load();
        i18n::install(s.language);
    }

    QCommandLineParser p;
    p.setApplicationDescription(QCoreApplication::translate("main", "FT-8 Next – natív FT8 program Linuxra"));
    p.addHelpOption();
    p.addVersionOption();
    p.addPositionalArgument("wav", QCoreApplication::translate("main", "WAV fájl(ok) dekódolása indításkor"));
    QCommandLineOption shot("screenshot",
                            QCoreApplication::translate("main", "Képernyőkép mentése a fájlba, majd kilépés (fejlesztői)."),
                            "png");
    p.addOption(shot);
    p.process(app);

    MainWindow w;
    w.show();
    for (const QString& f : p.positionalArguments())
        w.decodeFile(f);
    if (p.isSet(shot)) {
        const QString file = p.value(shot);
        const int delayMs = qEnvironmentVariableIntValue("FT8NEXT_SCREENSHOT_DELAY_MS") > 0
                                ? qEnvironmentVariableIntValue("FT8NEXT_SCREENSHOT_DELAY_MS")
                                : 2500;
        QTimer::singleShot(delayMs, &w, [&w, file] {
            w.grab().save(file);
            QApplication::quit();
        });
    }
    return app.exec();
}
