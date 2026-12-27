// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next application tests (Qt parts, no external framework). No translator is
// installed: the texts are the Hungarian source strings.
#include "DecodeTableModel.h"
#include "Faceplate.h"
#include "Speech.h"
#include "UpdateCheck.h"
#include "core/cty.hpp"
#include "core/qso.hpp"
#include "core/worked.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include <cmath>

#include <cstdio>

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

static DecodeRow row(const char* text, int snr, int freq = 1500)
{
    DecodeRow r;
    r.text = text;
    r.snr = snr;
    r.freq = freq;
    const auto pm = ft8::parseMessage(text);
    r.isCq = pm.cq;
    r.toMe = pm.to == "HG0MV" || pm.rr73To == "HG0MV";
    return r;
}

static void testRowText()
{
    auto a = row("HG0MV DL2XYZ JO31", -3, 1204);
    a.country = "Németország";
    CHECK(speech::rowText(a) == "DL2XYZ, téged hív, -3 decibel, Németország, 1204 Hz");
    CHECK(speech::rowText(row("HG0MV DL2XYZ -12", 5)).startsWith("DL2XYZ, neked: -12, +5 decibel"));
    auto c = row("CQ DX HA1ABC JN97", -10);
    c.alert = int(ft8::Alert::NewDxcc);
    CHECK(speech::rowText(c).startsWith("HA1ABC, CQ DX, új DXCC, -10 decibel"));
    CHECK(speech::rowText(row("F5ABC ON4XYZ 73", -8)).startsWith("ON4XYZ, F5ABC állomásnak: 73"));
    auto t = row("CQ HG0MV JN97", 0);
    t.transmitted = true;
    CHECK(speech::rowText(t) == "Adtam: CQ HG0MV JN97");
    CHECK(speech::rowText(row("HELLO", -10)).startsWith("HELLO, -10 decibel"));
    const QString h = speech::rowText(row("HG0MV <...> -05", -5));
    CHECK(!h.contains('<'));
    CHECK(h.startsWith("ismeretlen hívójel"));
    // Fox: one line acknowledges one station and reports to another: both are heard.
    const QString f = speech::rowText(row("K1ABC RR73; W9XYZ <KH7Z> -08", -8));
    CHECK(!f.contains('<'));
    CHECK(f.startsWith("KH7Z, RR73: K1ABC, -08: W9XYZ"));
}

static void testSlotAnnouncement()
{
    CHECK(speech::slotAnnouncement({row("CQ HA1ABC JN97", -10)}, false).text.isEmpty());
    CHECK(!speech::slotAnnouncement({row("CQ HA1ABC JN97", -10)}, true).text.isEmpty());
    QVector<DecodeRow> many;
    for (int i = 0; i < 20; ++i)
        many << row("CQ HA1ABC JN97", -10);
    many << row("HG0MV DL2XYZ JO31", -3);
    const auto s = speech::slotAnnouncement(many, true);
    CHECK(s.urgent);
    CHECK(s.text.startsWith("DL2XYZ, téged hív"));
    CHECK(s.text.endsWith("és még 18"));
    auto dxcc = row("CQ VK9XX QH50", -15);
    dxcc.alert = int(ft8::Alert::NewDxcc);
    const auto n = speech::slotAnnouncement({row("CQ HA1ABC JN97", -10), dxcc}, false);
    CHECK(!n.urgent);
    CHECK(n.text.startsWith("VK9XX, CQ, új DXCC"));
    CHECK(!n.text.contains("HA1ABC"));
}

static void testAnnouncing()
{
    CHECK(speech::canAnnounce() == (QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)));
    // A warning that keeps coming back is not said again and again.
    speech::Repeats r;
    CHECK(r.fresh("Hang: hiba", 1000));
    r.said("Hang: hiba", 1000);
    CHECK(!r.fresh("Hang: hiba", 30000));
    CHECK(r.fresh("Más", 30000));
    CHECK(r.fresh("Hang: hiba", 61001));
}

static void testSpokenList()
{
    DecodeTableModel model;
    auto r = row("HG0MV DL2XYZ JO31", -3, 1204);
    model.append({r});
    QsoFilterModel proxy;
    proxy.setSourceModel(&model);
    CHECK(proxy.columnCount() == DecodeTableModel::ColumnCount);
    proxy.setSpoken(true);
    CHECK(proxy.columnCount() == 1);
    CHECK(proxy.data(proxy.index(0, 0)).toString() == speech::rowText(r));
    CHECK(proxy.data(proxy.index(0, 0), Qt::BackgroundRole).isValid());
    CHECK(proxy.mapToSource(proxy.index(0, 0)).row() == 0);
    proxy.setSpoken(false);
    CHECK(proxy.columnCount() == DecodeTableModel::ColumnCount);
}

static void testStatusIcons()
{
    StatusIcon icon(StatusIcon::Kind::Clock);
    CHECK(icon.focusPolicy() & Qt::TabFocus);
    icon.setStatusText("Óra: rendben");
    CHECK(icon.accessibleName() == "Óra: rendben");
    CHECK(icon.toolTip() == "Óra: rendben");
    int clicks = 0;
    icon.setOnClick([&] { ++clicks; });
    for (int key : {Qt::Key_Space, Qt::Key_Return, Qt::Key_Enter, Qt::Key_A}) {
        QKeyEvent e(QEvent::KeyPress, key, Qt::NoModifier);
        QApplication::sendEvent(&icon, &e);
    }
    CHECK(clicks == 3);
    Lamp lamp("Mod");
    CHECK(!(lamp.focusPolicy() & Qt::TabFocus));
    lamp.setOnClick([&] { ++clicks; });
    CHECK(lamp.focusPolicy() & Qt::TabFocus);
}

static void testStatusText()
{
    speech::Status s {"20m", 14074000, false, true, "CQ hívás", "CQ HG0MV JN97", NAN, NAN};
    CHECK(speech::statusText(s) == "20m, 14.074 megahertz, vétel, adás engedélyezve, CQ hívás, következő: CQ HG0MV JN97");
    s.transmitting = true;
    s.alc = 0.2;
    s.watts = 35;
    const QString t = speech::statusText(s);
    CHECK(t.contains("adásban"));
    CHECK(t.contains("ALC 20 százalék"));
    CHECK(t.contains("35 watt"));
    s.alc = NAN;
    CHECK(!speech::statusText(s).contains("ALC"));
    s.txEnabled = false;
    s.next.clear();
    CHECK(speech::statusText(s).contains("adás letiltva"));
    CHECK(!speech::statusText(s).contains("következő"));
}

static void testSpeechOutput()
{
    // Speech goes to the system default: that must not be the radio.
    CHECK(speech::mayReachRadio("", "alsa_output.usb-rig"));
    CHECK(speech::mayReachRadio("alsa_output.usb-rig", "alsa_output.usb-rig"));
    CHECK(!speech::mayReachRadio("alsa_output.usb-rig", "alsa_output.speaker"));
    CHECK(!speech::mayReachRadio("alsa_output.usb-rig", ""));   // default unknown
}

static void testReviewFixes()
{
    CHECK(speech::plain("<K1ABC/P> TE5T RR73") == "K1ABC/P TE5T RR73");
    CHECK(!speech::plain("<...> K1ABC RR73").contains('<'));
    DecodeRow tx;
    tx.transmitted = true;
    tx.text = "<K1ABC/P> TE5T RR73";
    CHECK(!speech::rowText(tx).contains('<'));

    speech::Edge e;   // only changes are reported
    CHECK(!e.changed(false));
    CHECK(e.changed(true));
    CHECK(!e.changed(true));
    CHECK(e.changed(false));

    speech::AlertMemory memory;   // one new DXCC is told once in a quarter of an hour
    DecodeRow dx;
    dx.text = "CQ 3Y0J JD15";
    dx.isCq = true;
    dx.alert = int(ft8::Alert::NewDxcc);
    CHECK(memory.filter({dx}, 0)[0].alert == int(ft8::Alert::NewDxcc));
    CHECK(memory.filter({dx}, 30000)[0].alert == 0);
    CHECK(memory.filter({dx}, 15 * 60000)[0].alert == int(ft8::Alert::NewDxcc));
    DecodeRow me = dx;   // calling us is never held back
    me.toMe = true;
    CHECK(memory.filter({me}, 15 * 60000 + 1)[0].alert == int(ft8::Alert::NewDxcc));
}

static void testUpdateVersions()
{
    CHECK(update::isNewer("v1.0.2", "1.0.1"));
    CHECK(update::isNewer("v1.10.0", "1.9.9"));
    CHECK(!update::isNewer("v1.0.1", "1.0.1"));
    CHECK(!update::isNewer("v1.0.0", "1.0.1"));
    CHECK(!update::isNewer("nightly", "1.0.1"));
    const auto r = update::parseLatest(
        R"({"tag_name":"v1.0.2","html_url":"https://github.com/hg0mv/ft8-next/releases/tag/v1.0.2"})");
    CHECK(r.version == "1.0.2");
    CHECK(update::parseLatest(R"({"tag_name":"v9","html_url":"https://example.com/x"})").version.isEmpty());
    CHECK(update::parseLatest("<html>").version.isEmpty());
    CHECK(update::parseLatest(R"({"message":"Not Found"})").version.isEmpty());
    CHECK(update::due(0, 1));
    CHECK(!update::due(1000, 1000 + 86399999));
    CHECK(update::due(1000, 1000 + 86400000));
    CHECK(update::due(5000, 1000));   // the clock was set back
}

static void spin(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static void testUpdateCheck()
{
    QTemporaryDir dir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QCoreApplication::setOrganizationName("ft8next-test");
    QCoreApplication::setApplicationName("ft8next-test");

    // A stand-in for GitHub: a fixed answer to every request.
    QByteArray status = "200 OK", body =
        R"({"tag_name":"v1.0.2","html_url":"https://github.com/hg0mv/ft8-next/releases/tag/v1.0.2"})";
    int requests = 0;
    QTcpServer server;
    CHECK(server.listen(QHostAddress::LocalHost));
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
        QTcpSocket* c = server.nextPendingConnection();
        QObject::connect(c, &QTcpSocket::readyRead, c, [&, c] {
            c->readAll();
            ++requests;
            c->write("HTTP/1.1 " + status + "\r\nConnection: close\r\nContent-Length: "
                     + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            c->disconnectFromHost();
        });
    });
    const QUrl api(QString("http://127.0.0.1:%1/latest").arg(server.serverPort()));

    struct Seen {
        int found = 0, asked = 0, upToDate = 0, failed = 0, cleared = 0;
    };
    auto watch = [](UpdateCheck& u, Seen& s) {
        QObject::connect(&u, &UpdateCheck::found, &u, [&s](const QString&, const QUrl&, bool asked) {
            ++s.found;
            s.asked += asked;
        });
        QObject::connect(&u, &UpdateCheck::upToDate, &u, [&s] { ++s.upToDate; });
        QObject::connect(&u, &UpdateCheck::failed, &u, [&s] { ++s.failed; });
        QObject::connect(&u, &UpdateCheck::cleared, &u, [&s] { ++s.cleared; });
    };
    auto run = [&](const char* current, bool manual) {
        Seen s;
        UpdateCheck u(current, api);
        watch(u, s);
        manual ? u.checkNow() : u.setAutomatic(true);
        spin(300);
        return s;
    };

    Seen s = run("1.0.1", true);
    CHECK(s.found == 1 && s.asked == 1 && requests == 1);

    s = run("1.0.2", true);
    CHECK(s.upToDate == 1 && s.found == 0);

    s = run("1.0.1", true);   // stored again
    const qint64 last = QSettings().value("update/lastCheck").toLongLong();
    status = "403 Forbidden";
    s = run("1.0.1", true);
    CHECK(s.failed == 1 && s.found == 0);
    CHECK(QSettings().value("update/version").toString() == "1.0.2");
    CHECK(last > 0);
    status = "200 OK";

    requests = 0;
    s = run("1.0.1", false);   // checked a moment ago: the stored release only
    CHECK(s.found == 1 && s.asked == 0 && requests == 0);
    s = run("1.0.2", false);   // the program has been updated since
    CHECK(s.found == 0 && requests == 0);

    Seen off;
    {
        UpdateCheck u("1.0.1", api);
        watch(u, off);
        u.setAutomatic(false);
        spin(200);
    }
    CHECK(off.cleared == 1 && off.found == 0 && requests == 0);

    QSettings().clear();
    Seen both;
    {
        UpdateCheck u("1.0.1", api);
        watch(u, both);
        u.setAutomatic(true);
        u.checkNow();   // while the automatic request is on its way
        spin(300);
    }
    CHECK(requests == 1 && both.found == 1 && both.asked == 1);

    // Switched off while the request is on its way: no button.
    QSettings().clear();
    Seen late;
    {
        UpdateCheck u("1.0.1", api);
        watch(u, late);
        u.setAutomatic(true);
        u.setAutomatic(false);
        spin(300);
    }
    CHECK(late.found == 0 && late.cleared == 1);

    // No answer at all (no network yet): the day's check is not used up.
    QSettings().clear();
    {
        QTcpServer gone;
        CHECK(gone.listen(QHostAddress::LocalHost));
        const QUrl dead(QString("http://127.0.0.1:%1/latest").arg(gone.serverPort()));
        gone.close();
        UpdateCheck u("1.0.1", dead);
        u.setAutomatic(true);
        // Windows takes seconds to give up on a closed port.
        for (int i = 0; i < 100 && QSettings().contains("update/lastCheck"); ++i)
            spin(100);
    }
    CHECK(QSettings().value("update/lastCheck").toLongLong() == 0);

    QSettings().clear();
    status = "403 Forbidden";
    s = run("1.0.1", false);   // the server did answer: not again today
    CHECK(QSettings().value("update/lastCheck").toLongLong() > 0);

    QSettings().clear();
    status = "500 Error";
    s = run("1.0.1", false);
    CHECK(s.failed == 0 && s.found == 0);
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    testRowText();
    testSlotAnnouncement();
    testAnnouncing();
    testSpokenList();
    testStatusIcons();
    testStatusText();
    testSpeechOutput();
    testReviewFixes();
    testUpdateVersions();
    testUpdateCheck();
    if (failures)
        std::fprintf(stderr, "%d failure(s)\n", failures);
    else
        std::printf("all app tests passed\n");
    return failures ? 1 : 0;
}
