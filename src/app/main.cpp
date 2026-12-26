// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - native FT8 for Linux and Windows.
#include "AppSettings.h"
#include "Faceplate.h"
#include "MainWindow.h"
#include "Translator.h"
#include "WebAuth.h"
#include "WebServer.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QNetworkInterface>
#include <QTextStream>
#include <QTimer>

#include <csignal>
#include <cstdio>
#include <cstring>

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

// Headless: Ctrl+C or a service stop ends the program; the handler only notes it.
static volatile std::sig_atomic_t stopRequested = 0;
static void requestStop(int) { stopRequested = 1; }

// Whatever asks the program to end, the transmitter must be released first.
static void catchStopSignals()
{
    std::signal(SIGINT, requestStop);
    std::signal(SIGTERM, requestStop);
#ifdef SIGHUP
    for (const int sig : {SIGHUP, SIGQUIT})
        if (std::signal(sig, requestStop) == SIG_IGN)
            std::signal(sig, SIG_IGN);   // started with nohup: leave it so
    std::signal(SIGPIPE, SIG_IGN);       // a closed terminal must not kill us mid-over
#endif
}

int main(int argc, char** argv)
{
#ifdef Q_OS_WIN
    attachParentConsole();
#endif
    // The platform must be chosen before QApplication exists.
    bool headless = false;
    for (int i = 1; i < argc; ++i)
        headless = headless || std::strcmp(argv[i], "--headless") == 0;
    bool noScreen = headless;
    for (int i = 1; i < argc; ++i)
        noScreen = noScreen || std::strcmp(argv[i], "--set-web-password") == 0;
    if (noScreen)
        qputenv("QT_QPA_PLATFORM", "offscreen");
    // Exact fractional scaling (e.g. 125 %, 150 %) instead of rounding to whole factors.
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    QApplication::setOrganizationName("ft8next");
    QApplication::setApplicationName("FT-8 Next");
    QApplication::setApplicationVersion(FT8NEXT_VERSION);
    QApplication::setDesktopFileName("io.github.hg0mv.FT8Next");
    QApplication::setWindowIcon(QIcon(":/ui/ft8next.png"));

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
    p.addOption({"headless", QCoreApplication::translate("main", "Ablak nélkül fut, böngészőből vezérelhető.")});
    p.addOption({"web-port", QCoreApplication::translate("main", "A webes vezérlés portja."), "port"});
    p.addOption({"set-web-password", QCoreApplication::translate("main", "A webes jelszó megadása a szabványos bemeneten, majd kilépés.")});
    p.process(app);
    // Only now: --help and --version exit() inside process(), and Qt warns if fonts are loaded by then.
    faceplate::loadFonts();

    if (p.isSet("set-web-password")) {
        const QString password = QTextStream(stdin).readLine();
        if (password.size() < webauth::kMinPassword) {
            std::fprintf(stderr, "%s\n", qPrintable(QCoreApplication::translate("main", "A jelszó legalább %1 karakter legyen.").arg(webauth::kMinPassword)));
            return 1;
        }
        AppSettings s;
        s.load();
        s.webPasswordHash = webauth::hashPassword(password);
        s.saveWeb();
        return 0;
    }

    if (headless) {
        AppSettings s;
        s.load();
        if (!s.isComplete()) {
            std::fprintf(stderr, "%s\n", qPrintable(QCoreApplication::translate("main", "Hiányzik a hívójel vagy a lokátor: előbb a programot ablakkal indítva állítsd be.")));
            return 1;
        }
    }

    int webPort = 0;
    QString webHash;
    if (headless) {
        AppSettings s;
        s.load();
        webPort = p.isSet("web-port") ? p.value("web-port").toInt() : s.webPort;
        if (webPort < 1 || webPort > 65535) {
            std::fprintf(stderr, "%s\n", qPrintable(QCoreApplication::translate("main", "Hibás port.")));
            return 1;
        }
        if (s.webPasswordHash.isEmpty()) {
            const QString password = webauth::randomPassword(14);
            s.webPasswordHash = webauth::hashPassword(password);
            s.saveWeb();
            std::printf("Web password: %s\n%s\n", qPrintable(password), qPrintable(QCoreApplication::translate("main", "Ez most jelenik meg utoljára. Új jelszó: ft8next --set-web-password")));
        }
        webHash = s.webPasswordHash;
    }

    MainWindow w(headless);
    if (headless) {
        catchStopSignals();
        auto* stopTimer = new QTimer(&w);
        QObject::connect(stopTimer, &QTimer::timeout, &w, [&w] {
            if (stopRequested) {
                w.shutdown();
                QApplication::exit(0);
            }
        });
        stopTimer->start(200);
        auto* web = new WebServer(&w, webHash, &w);
        if (!web->start(static_cast<quint16>(webPort))) {
            std::fprintf(stderr, "%s: %s\n", qPrintable(QCoreApplication::translate("main", "A webes kiszolgáló nem indult el")), qPrintable(web->error()));
            w.shutdown();
            return 1;
        }
        const auto addresses = QNetworkInterface::allAddresses();
        for (const QHostAddress& a : addresses)
            if (a.protocol() == QAbstractSocket::IPv4Protocol)
                std::printf("http://%s:%d\n", qPrintable(a.toString()), webPort);
        std::fflush(stdout);
    } else {
        w.show();
    }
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
