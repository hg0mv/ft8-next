// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next application tests (Qt parts, no external framework). No translator is
// installed: the texts are the Hungarian source strings.
#include "DecodeTableModel.h"
#include "Faceplate.h"
#include "Speech.h"
#include "core/cty.hpp"
#include "core/qso.hpp"
#include "core/worked.hpp"

#include <QApplication>
#include <QKeyEvent>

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
    if (failures)
        std::fprintf(stderr, "%d failure(s)\n", failures);
    else
        std::printf("all app tests passed\n");
    return failures ? 1 : 0;
}
