// SPDX-License-Identifier: GPL-3.0-or-later
#include "AppSettings.h"
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

void AppSettings::load()
{
    QSettings s;
    myCall = s.value("station/call").toString();
    myGrid = s.value("station/grid").toString();
    audioIn = s.value("audio/in").toString();
    audioOut = s.value("audio/out").toString();
    txLevelDb = s.value("audio/txLevelDb", txLevelDb).toDouble();
    rig.model = s.value("rig/model", 0).toInt();
    rig.port = s.value("rig/port").toString();
    rig.baud = s.value("rig/baud", 0).toInt();
    rig.pttMethod = s.value("rig/ptt", "CAT").toString();
    rig.pttPort = s.value("rig/pttPort").toString();
    rig.catEnabled = s.value("rig/cat", true).toBool();
    rig.dataBits = s.value("rig/dataBits", 0).toInt();
    rig.stopBits = s.value("rig/stopBits", 0).toInt();
    rig.parity = s.value("rig/parity").toString();
    rig.handshake = s.value("rig/handshake").toString();
    rig.dtrState = s.value("rig/dtr").toString();
    rig.rtsState = s.value("rig/rts").toString();
    rig.writeDelayMs = s.value("rig/writeDelay", 0).toInt();
    rig.civAddress = s.value("rig/civAddress").toString();
    rig.pollMs = s.value("rig/pollMs", rig.pollMs).toInt();
    rig.modeControl = s.value("rig/modeControl", rig.modeControl).toString();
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
    apDecoding = s.value("decoder/ap", apDecoding).toBool();
    alertNewDxcc = s.value("alerts/newDxcc", alertNewDxcc).toBool();
    alertNewDxccBand = s.value("alerts/newDxccBand", alertNewDxccBand).toBool();
    alertNewGrid = s.value("alerts/newGrid", alertNewGrid).toBool();
    alertNewGridBand = s.value("alerts/newGridBand", alertNewGridBand).toBool();
    alertNewCall = s.value("alerts/newCall", alertNewCall).toBool();
    alertNewCallBand = s.value("alerts/newCallBand", alertNewCallBand).toBool();
    alertNotify = s.value("alerts/notify", alertNotify).toBool();
    lotwMark = s.value("alerts/lotwMark", lotwMark).toBool();
    qsl.lotwEnabled = s.value("qsl/lotw", qsl.lotwEnabled).toBool();
    qsl.tqslPath = s.value("qsl/tqslPath", qsl.tqslPath).toString();
    qsl.lotwLocation = s.value("qsl/lotwLocation", qsl.lotwLocation).toString();
    qsl.qrzEnabled = s.value("qsl/qrz", qsl.qrzEnabled).toBool();
    qsl.qrzKey = s.value("qsl/qrzKey", qsl.qrzKey).toString();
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
}

void AppSettings::save() const
{
    QSettings s;
    s.setValue("station/call", myCall);
    s.setValue("station/grid", myGrid);
    s.setValue("audio/in", audioIn);
    s.setValue("audio/out", audioOut);
    s.setValue("audio/txLevelDb", txLevelDb);
    s.setValue("rig/model", rig.model);
    s.setValue("rig/port", rig.port);
    s.setValue("rig/baud", rig.baud);
    s.setValue("rig/ptt", rig.pttMethod);
    s.setValue("rig/pttPort", rig.pttPort);
    s.setValue("rig/cat", rig.catEnabled);
    s.setValue("rig/dataBits", rig.dataBits);
    s.setValue("rig/stopBits", rig.stopBits);
    s.setValue("rig/parity", rig.parity);
    s.setValue("rig/handshake", rig.handshake);
    s.setValue("rig/dtr", rig.dtrState);
    s.setValue("rig/rts", rig.rtsState);
    s.setValue("rig/writeDelay", rig.writeDelayMs);
    s.setValue("rig/civAddress", rig.civAddress);
    s.setValue("rig/pollMs", rig.pollMs);
    s.setValue("rig/modeControl", rig.modeControl);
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
    s.setValue("decoder/ap", apDecoding);
    s.setValue("alerts/newDxcc", alertNewDxcc);
    s.setValue("alerts/newDxccBand", alertNewDxccBand);
    s.setValue("alerts/newGrid", alertNewGrid);
    s.setValue("alerts/newGridBand", alertNewGridBand);
    s.setValue("alerts/newCall", alertNewCall);
    s.setValue("alerts/newCallBand", alertNewCallBand);
    s.setValue("alerts/notify", alertNotify);
    s.setValue("alerts/lotwMark", lotwMark);
    s.setValue("qsl/lotw", qsl.lotwEnabled);
    s.setValue("qsl/tqslPath", qsl.tqslPath);
    s.setValue("qsl/lotwLocation", qsl.lotwLocation);
    s.setValue("qsl/qrz", qsl.qrzEnabled);
    s.setValue("qsl/qrzKey", qsl.qrzKey);
    s.setValue("alerts/extraLogs", extraLogs);
    s.setValue("decoder/minFreq", decoderMinFreq);
    s.setValue("decoder/maxFreq", decoderMaxFreq);
}
