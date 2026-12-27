// SPDX-License-Identifier: GPL-3.0-or-later
#include "AppSettings.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>

namespace {
// The radio keys, the same at top level (live values) and in each profile.
// R is AppSettings or RadioProfile.
template <typename R> void readRadio(const QSettings& s, R& r)
{
    r.audioIn = s.value("audio/in").toString();
    r.audioOut = s.value("audio/out").toString();
    r.txLevelDb = s.value("audio/txLevelDb", r.txLevelDb).toDouble();
    r.rig.model = s.value("rig/model", 0).toInt();
    r.rig.port = s.value("rig/port").toString();
    r.rig.baud = s.value("rig/baud", 0).toInt();
    r.rig.pttMethod = s.value("rig/ptt", "CAT").toString();
    r.rig.pttPort = s.value("rig/pttPort").toString();
    r.rig.catEnabled = s.value("rig/cat", true).toBool();
    r.rig.dataBits = s.value("rig/dataBits", 0).toInt();
    r.rig.stopBits = s.value("rig/stopBits", 0).toInt();
    r.rig.parity = s.value("rig/parity").toString();
    r.rig.handshake = s.value("rig/handshake").toString();
    r.rig.dtrState = s.value("rig/dtr").toString();
    r.rig.rtsState = s.value("rig/rts").toString();
    r.rig.writeDelayMs = s.value("rig/writeDelay", 0).toInt();
    r.rig.civAddress = s.value("rig/civAddress").toString();
    r.rig.pollMs = s.value("rig/pollMs", r.rig.pollMs).toInt();
    r.rig.modeControl = s.value("rig/modeControl", r.rig.modeControl).toString();
}

template <typename R> void writeRadio(QSettings& s, const R& r)
{
    s.setValue("audio/in", r.audioIn);
    s.setValue("audio/out", r.audioOut);
    s.setValue("audio/txLevelDb", r.txLevelDb);
    s.setValue("rig/model", r.rig.model);
    s.setValue("rig/port", r.rig.port);
    s.setValue("rig/baud", r.rig.baud);
    s.setValue("rig/ptt", r.rig.pttMethod);
    s.setValue("rig/pttPort", r.rig.pttPort);
    s.setValue("rig/cat", r.rig.catEnabled);
    s.setValue("rig/dataBits", r.rig.dataBits);
    s.setValue("rig/stopBits", r.rig.stopBits);
    s.setValue("rig/parity", r.rig.parity);
    s.setValue("rig/handshake", r.rig.handshake);
    s.setValue("rig/dtr", r.rig.dtrState);
    s.setValue("rig/rts", r.rig.rtsState);
    s.setValue("rig/writeDelay", r.rig.writeDelayMs);
    s.setValue("rig/civAddress", r.rig.civAddress);
    s.setValue("rig/pollMs", r.rig.pollMs);
    s.setValue("rig/modeControl", r.rig.modeControl);
}
} // namespace

void AppSettings::apply(const RadioProfile& p)
{
    rig = p.rig;
    audioIn = p.audioIn;
    audioOut = p.audioOut;
    txLevelDb = p.txLevelDb;
}

bool AppSettings::nameFree(const QString& name, int except) const
{
    if (name.isEmpty())
        return false;
    for (int i = 0; i < profiles.size(); ++i)
        if (i != except && profiles[i].name == name)
            return false;
    return true;
}

void AppSettings::selectProfile(int i)
{
    if (i < 0 || i >= profiles.size() || i == activeProfile)
        return;
    profiles[activeProfile] = liveProfile(profiles[activeProfile].name);
    activeProfile = i;
    apply(profiles[i]);
}

bool AppSettings::addProfile(const QString& name)
{
    const QString n = name.trimmed();
    if (!nameFree(n, -1))
        return false;
    profiles[activeProfile] = liveProfile(profiles[activeProfile].name);
    profiles.append(liveProfile(n));
    activeProfile = profiles.size() - 1;
    return true;
}

bool AppSettings::renameProfile(int i, const QString& name)
{
    const QString n = name.trimmed();
    if (i < 0 || i >= profiles.size() || !nameFree(n, i))
        return false;
    profiles[i].name = n;
    return true;
}

void AppSettings::removeProfile(int i)
{
    if (i < 0 || i >= profiles.size() || profiles.size() < 2)
        return;
    const bool active = i == activeProfile;
    profiles.removeAt(i);
    if (i < activeProfile || activeProfile >= profiles.size())
        --activeProfile;
    if (active)
        apply(profiles[activeProfile]);
}

void AppSettings::load()
{
    QSettings s;
    myCall = s.value("station/call").toString();
    myGrid = s.value("station/grid").toString();
    readRadio(s, *this);
    dialFreq = s.value("radio/dialFreq", dialFreq).toDouble();
    mode = s.value("radio/mode", mode).toString() == "FT4" ? "FT4" : "FT8";
    rxFreq = s.value("radio/rxFreq", rxFreq).toInt();
    txFreq = s.value("radio/txFreq", txFreq).toInt();
    holdTxFreq = s.value("radio/holdTx", holdTxFreq).toBool();
    decodeFontPt = s.value("ui/decodeFontPt", decodeFontPt).toInt();
    language = s.value("ui/language", language).toString();
    udpEnabled = s.value("udp/enabled", udpEnabled).toBool();
    pskEnabled = s.value("psk/enabled", pskEnabled).toBool();
    pskAntenna = s.value("psk/antenna", pskAntenna).toString();
    ntpCheck = s.value("clock/ntpCheck", ntpCheck).toBool();
    ntpServer = s.value("clock/ntpServer", ntpServer).toString().trimmed();
    if (ntpServer.isEmpty())
        ntpServer = "pool.ntp.org";
    udpHost = s.value("udp/host", udpHost).toString();
    udpPort = s.value("udp/port", udpPort).toInt();
    maxRetries = s.value("qso/maxRetries", maxRetries).toInt();
    webPort = std::clamp(s.value("web/port", 8073).toInt(), 1, 65535);
    webPasswordHash = s.value("web/passwordHash").toString();
    contest = std::clamp(s.value("qso/contest", 0).toInt(), 0, 6);
    fdClass = s.value("qso/fdClass", fdClass).toString();
    fdSection = s.value("qso/fdSection", fdSection).toString();
    ruState = s.value("qso/ruState", ruState).toString();
    ruSerial = std::clamp(s.value("qso/ruSerial", 1).toInt(), 1, 7999);
    vhfSerial = std::clamp(s.value("qso/vhfSerial", 1).toInt(), 1, 2047);
    apDecoding = s.value("decoder/ap", apDecoding).toBool();
    alertNewDxcc = s.value("alerts/newDxcc", alertNewDxcc).toBool();
    alertNewDxccBand = s.value("alerts/newDxccBand", alertNewDxccBand).toBool();
    alertNewGrid = s.value("alerts/newGrid", alertNewGrid).toBool();
    alertNewGridBand = s.value("alerts/newGridBand", alertNewGridBand).toBool();
    alertNewCall = s.value("alerts/newCall", alertNewCall).toBool();
    alertNewCallBand = s.value("alerts/newCallBand", alertNewCallBand).toBool();
    alertNotify = s.value("alerts/notify", alertNotify).toBool();
    lotwMark = s.value("alerts/lotwMark", lotwMark).toBool();
    speak = s.value("a11y/speak", speak).toBool();
    checkUpdates = s.value("update/check", checkUpdates).toBool();
    speakCq = s.value("a11y/speakCq", speakCq).toBool();
    spokenList = s.value("a11y/spokenList", spokenList).toBool();
    qsl.lotwEnabled = s.value("qsl/lotw", qsl.lotwEnabled).toBool();
    qsl.tqslPath = s.value("qsl/tqslPath", qsl.tqslPath).toString();
    qsl.lotwLocation = s.value("qsl/lotwLocation", qsl.lotwLocation).toString();
    qsl.qrzEnabled = s.value("qsl/qrz", qsl.qrzEnabled).toBool();
    qsl.qrzKey = s.value("qsl/qrzKey", qsl.qrzKey).toString();
    qsl.wavelogEnabled = s.value("qsl/wavelog", qsl.wavelogEnabled).toBool();
    qsl.wavelogUrl = s.value("qsl/wavelogUrl", qsl.wavelogUrl).toString();
    qsl.wavelogKey = s.value("qsl/wavelogKey", qsl.wavelogKey).toString();
    qsl.wavelogStation = s.value("qsl/wavelogStation", qsl.wavelogStation).toString();
    qsl.wavelogStationName = s.value("qsl/wavelogStationName", qsl.wavelogStationName).toString();
    if (s.contains("alerts/extraLogs")) {
        extraLogs = s.value("alerts/extraLogs").toStringList();
    } else {
        // First run: count QSOs from the usual WSJT-X / JTDX logs too.
        // ~/.local/share on Linux, %LOCALAPPDATA% on Windows.
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
        for (const char* rel : {"WSJT-X/wsjtx_log.adi", "JTDX/wsjtx_log.adi"}) {
            const QString p = data.filePath(rel);
            if (QFileInfo::exists(p))
                extraLogs << p;
        }
    }
    decoderMinFreq = s.value("decoder/minFreq", decoderMinFreq).toDouble();
    decoderMaxFreq = s.value("decoder/maxFreq", decoderMaxFreq).toDouble();

    profiles.clear();
    const int n = s.beginReadArray("profiles");
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        RadioProfile p;
        p.name = s.value("name").toString();
        readRadio(s, p);
        profiles.append(p);
    }
    s.endArray();
    if (profiles.isEmpty())
        profiles.append(liveProfile(QCoreApplication::translate("AppSettings", "Rádió %1").arg(1)));
    activeProfile = std::clamp(s.value("radio/profile", 0).toInt(), 0, static_cast<int>(profiles.size()) - 1);
}

void AppSettings::saveWeb() const
{
    QSettings s;
    s.setValue("web/port", webPort);
    s.setValue("web/passwordHash", webPasswordHash);
}

void AppSettings::save() const
{
    QSettings s;
    if (stateOnly) {
        s.setValue("radio/dialFreq", dialFreq);
        s.setValue("radio/mode", mode);
        s.setValue("radio/rxFreq", rxFreq);
        s.setValue("radio/txFreq", txFreq);
        s.setValue("qso/ruSerial", ruSerial);
        s.setValue("qso/vhfSerial", vhfSerial);
        return;
    }
    s.setValue("station/call", myCall);
    s.setValue("station/grid", myGrid);
    writeRadio(s, *this);
    s.setValue("radio/dialFreq", dialFreq);
    s.setValue("radio/mode", mode);
    s.setValue("radio/rxFreq", rxFreq);
    s.setValue("radio/txFreq", txFreq);
    s.setValue("radio/holdTx", holdTxFreq);
    s.setValue("ui/decodeFontPt", decodeFontPt);
    s.remove("ui/dark"); // the light theme is gone
    s.setValue("ui/language", language);
    s.setValue("udp/enabled", udpEnabled);
    s.setValue("psk/enabled", pskEnabled);
    s.setValue("psk/antenna", pskAntenna);
    s.setValue("clock/ntpCheck", ntpCheck);
    s.setValue("clock/ntpServer", ntpServer);
    s.setValue("udp/host", udpHost);
    s.setValue("udp/port", udpPort);
    s.setValue("qso/maxRetries", maxRetries);
    s.setValue("qso/contest", contest);
    s.setValue("qso/fdClass", fdClass);
    s.setValue("qso/fdSection", fdSection);
    s.setValue("qso/ruState", ruState);
    s.setValue("qso/ruSerial", ruSerial);
    s.setValue("qso/vhfSerial", vhfSerial);
    s.setValue("decoder/ap", apDecoding);
    s.setValue("alerts/newDxcc", alertNewDxcc);
    s.setValue("alerts/newDxccBand", alertNewDxccBand);
    s.setValue("alerts/newGrid", alertNewGrid);
    s.setValue("alerts/newGridBand", alertNewGridBand);
    s.setValue("alerts/newCall", alertNewCall);
    s.setValue("alerts/newCallBand", alertNewCallBand);
    s.setValue("alerts/notify", alertNotify);
    s.setValue("alerts/lotwMark", lotwMark);
    s.setValue("a11y/speak", speak);
    s.setValue("update/check", checkUpdates);
    s.setValue("a11y/speakCq", speakCq);
    s.setValue("a11y/spokenList", spokenList);
    s.setValue("qsl/lotw", qsl.lotwEnabled);
    s.setValue("qsl/tqslPath", qsl.tqslPath);
    s.setValue("qsl/lotwLocation", qsl.lotwLocation);
    s.setValue("qsl/qrz", qsl.qrzEnabled);
    s.setValue("qsl/qrzKey", qsl.qrzKey);
    s.setValue("qsl/wavelog", qsl.wavelogEnabled);
    s.setValue("qsl/wavelogUrl", qsl.wavelogUrl);
    s.setValue("qsl/wavelogKey", qsl.wavelogKey);
    s.setValue("qsl/wavelogStation", qsl.wavelogStation);
    s.setValue("qsl/wavelogStationName", qsl.wavelogStationName);
    s.setValue("alerts/extraLogs", extraLogs);
    s.setValue("decoder/minFreq", decoderMinFreq);
    s.setValue("decoder/maxFreq", decoderMaxFreq);

    s.remove("profiles");
    s.setValue("radio/profile", activeProfile);
    s.beginWriteArray("profiles", profiles.size());
    for (int i = 0; i < profiles.size(); ++i) {
        s.setArrayIndex(i);
        const RadioProfile p = i == activeProfile ? liveProfile(profiles[i].name) : profiles[i];
        s.setValue("name", p.name);
        writeRadio(s, p);
    }
    s.endArray();
}
