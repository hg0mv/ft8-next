// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "QslUploader.h"
#include "rig/RigControl.h"
#include <QString>
#include <QStringList>

struct AppSettings {
    QString myCall;
    QString myGrid;
    QString audioIn;           // PipeWire node.name, empty = default
    QString audioOut;
    RigSettings rig;
    double dialFreq = 14074000;
    QString mode = "FT8";       // "FT8" or "FT4"
    int rxFreq = 1500;
    int txFreq = 1500;
    bool holdTxFreq = false;
    double txLevelDb = -10.0;  // digital attenuation of the TX audio
    int decodeFontPt = 11;
    QString language;           // "" = system language (English if not supported)
    bool udpEnabled = true;
    bool pskEnabled = true;     // upload spots to pskreporter.info
    QString pskAntenna;
    bool ntpCheck = true;       // measure the clock against an NTP server
    QString ntpServer = "pool.ntp.org";
    QString udpHost = "127.0.0.1";
    int udpPort = 2237;
    int maxRetries = 6;
    bool apDecoding = true;     // a priori decoding of weak replies
    double decoderMinFreq = 100;
    double decoderMaxFreq = 3000;
    // Alerts (worked-before highlighting).
    bool alertNewDxcc = true;
    bool alertNewDxccBand = true;
    bool alertNewGrid = true;
    bool alertNewGridBand = false;
    bool alertNewCall = false;
    bool alertNewCallBand = false;
    bool alertNotify = true;     // desktop notification for new DXCC (band)
    bool lotwMark = true;       // mark LoTW users (downloads ARRL's list weekly)
    QStringList extraLogs;      // other ADIF logs counted as worked (e.g. WSJT-X)
    QslSettings qsl;            // LoTW / QRZ upload

    void load();
    void save() const;
    bool isComplete() const { return !myCall.isEmpty() && myGrid.size() >= 4; }
};
