// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - native FT8 for Linux and Windows.
#include "AppSettings.h"
#include "Faceplate.h"
#include "MainWindow.h"
#include "Translator.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QTimer>

#ifdef Q_OS_WIN
#include <windows.h>

#include <cstdio>

// A GUI program has no console: when started from one (ft8next --version),
// print there instead of nowhere. Output already redirected (a pipe) stays.
static void attachParentConsole()
{
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    bool text = out != nullptr && out != INVALID_HANDLE_VALUE;
    if (!text && AttachConsole(ATTACH_PARENT_PROCESS)) {
        std::freopen("CONOUT$", "w", stdout);
        std::freopen("CONOUT$", "w", stderr);
        text = true;
    }
    // --help and --version print there instead of opening a message box.
    if (text)
        qputenv("QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES", "1");
}
#endif

int main(int argc, char** argv)
{
#ifdef Q_OS_WIN
    attachParentConsole();
#endif
    // Exact fractional scaling (e.g. 125 %, 150 %) instead of rounding to whole factors.
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    QApplication::setOrganizationName("ft8next");
    QApplication::setApplicationName("FT-8 Next");
    QApplication::setApplicationVersion(FT8NEXT_VERSION);
    QApplication::setDesktopFileName("io.github.hg0mv.FT8Next");
    QApplication::setWindowIcon(QIcon(":/ui/ft8next.png"));

    faceplate::loadFonts();
    {
        AppSettings s;
        s.load();
        i18n::install(s.language);
    }

    QCommandLineParser p;
    p.setApplicationDescription(QCoreApplication::translate("main", "FT-8 Next – natív FT8 és FT4 program"));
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
            QApplication::exit(0);   // not quit(): that closes the window, which asks first
        });
    }
    return app.exec();
}
