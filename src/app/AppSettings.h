// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "QslUploader.h"
#include "rig/RigControl.h"
#include <QString>
#include <QStringList>

// Everything that belongs to one radio.
struct RadioProfile {
    QString name;
    RigSettings rig;
    QString audioIn, audioOut;
    double txLevelDb = -10.0;
};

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
    int contest = 0;   // ft8::Contest
    int webPort = 8073;          // web control of "--headless"
    QString webPasswordHash;     // empty: none set yet
    // Headless runs for days: it writes back only what it changes itself, so that
    // edits made meanwhile by the desktop program or the command line survive.
    bool stateOnly = false;
    void saveWeb() const;        // the two web keys; save() leaves them alone
    QString fdClass = "1D", fdSection = "DX";   // ARRL Field Day exchange
    QString ruState;                            // FT Roundup: state, empty = serial number
    int ruSerial = 1;                           // next serial number to give
    int vhfSerial = 1;                          // EU VHF, at most 2047 on the air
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
    bool speak = true;          // announce important events to a screen reader
    bool speakCq = false;       // ...CQ calls too
    bool spokenList = false;    // one-column decode list for screen readers
    bool lotwMark = true;       // mark LoTW users (downloads ARRL's list weekly)
    bool checkUpdates = true;   // ask GitHub once a day for a newer release
    QStringList extraLogs;      // other ADIF logs counted as worked (e.g. WSJT-X)
    QslSettings qsl;            // LoTW / QRZ / Wavelog upload

    // The radio fields above (rig, audio, TX level) are the live values; save()
    // stores them in the active profile.
    QList<RadioProfile> profiles;
    int activeProfile = 0;

    void selectProfile(int i);
    bool addProfile(const QString& name);              // copy of the live values, selected
    bool renameProfile(int i, const QString& name);    // false: empty or taken
    void removeProfile(int i);                         // the last one stays

    void load();
    void save() const;
    bool isComplete() const { return !myCall.isEmpty() && myGrid.size() >= 4; }

private:
    RadioProfile liveProfile(const QString& name) const { return {name, rig, audioIn, audioOut, txLevelDb}; }
    void apply(const RadioProfile& p);
    bool nameFree(const QString& name, int except) const;
};
