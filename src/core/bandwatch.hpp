// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - band monitor: which bands are open, from PSK Reporter's
// reception reports (https://pskreporter.info/pskdev.html). Parsing and
// summing up only; the app fetches the data.
#pragma once

#include "core/geo.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ft8 {

struct ReceptionReport {
    std::string receiverCall, receiverLocator;
    std::string senderCall, senderLocator;
    std::string mode;
    uint64_t frequencyHz = 0;
    int64_t timeUtc = 0;      // flowStartSeconds, Unix seconds
    std::optional<int> snr;   // sNR, if the receiver sent one
};

struct PskQueryResult {
    bool ok = false;          // a <receptionReports> document was found
    std::string error;        // otherwise: the start of what came back
    std::vector<ReceptionReport> reports;
    uint64_t lastSequenceNumber = 0;
};

// Parses the XML answer of retrieve.pskreporter.info/query.
PskQueryResult parsePskQuery(const std::string& xml);

// The amateur bands the program has presets for, low to high.
struct BandEdges {
    const char* name;   // "20 m", as in the band selector
    uint64_t lo, hi;    // Hz
};
const std::vector<BandEdges>& amateurBands();
// Index into amateurBands(), or -1 outside the bands.
int bandIndexOf(uint64_t hz);

// How open a band looks.
enum class Opening { None, Weak, Open, Good };

struct BandActivity {
    std::string band;
    int reports = 0;
    int stations = 0;           // distinct callsigns at the far end
    std::optional<int> bestSnr;
    double maxKm = 0;           // 0 if no far end had a locator
    std::string farthestCall;
    int64_t latest = 0;         // newest report, Unix seconds
    std::vector<std::pair<std::string, double>> farthest;   // up to 5, farthest first (call, km; km < 0: unknown)
    Opening opening = Opening::None;
};

// Which end of each report is "the other station".
enum class Side {
    HeardMe,   // reports of my signal: the far end is the receiver
    NearMe,    // reports by receivers around me: the far end is the sender
};

// One entry per amateurBands() band. Reports older than now - windowSec are
// left out; 'home' is my locator ("KN07" or "KN07ab"), used for distances.
// 'self' (my call) is never counted as a far end.
std::vector<BandActivity> summarizeBands(const std::vector<ReceptionReport>& reports, Side side,
                                         const std::string& home, const std::string& self, int64_t nowUtc,
                                         int64_t windowSec);

// The rating behind BandActivity::opening.
Opening rateOpening(int stations, double maxKm);

} // namespace ft8
