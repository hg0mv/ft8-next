// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - clock check helpers: SNTP (RFC 4330) packet build/parse, DT
// statistics of received signals and the combined verdict. No networking
// here: the app sends and receives the bytes.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace ft8 {

// Unix time in microseconds.
using UnixUs = int64_t;

// A 48-byte client request (version 4, mode 3). The transmit timestamp is our
// send time; a valid answer echoes it back as its originate timestamp.
std::array<uint8_t, 48> sntpRequest(UnixUs sendTime);

struct SntpSample {
    bool ok = false;
    double offsetMs = 0;   // add this to the local clock to get the server's time
    double delayMs = 0;    // round trip, without the server's processing time
    int stratum = 0;
    const char* error = ""; // short English reason when !ok (for the log)
};

// t1 = our send time (as written into the request), t4 = our receive time.
SntpSample sntpParse(const uint8_t* data, size_t size, UnixUs t1, UnixUs t4);

// Of several answers the one with the shortest round trip is the most accurate.
std::optional<SntpSample> bestSntpSample(const std::vector<SntpSample>& samples);

// DT (time offset of received signals, seconds) over recent decodes.
struct DtStats {
    int count = 0;
    double mean = 0;
    double median = 0;
    double spread = 0;      // median absolute deviation (robust spread)
};
DtStats dtStats(const std::vector<float>& dts);

// Thresholds. FT8 tolerates about ±1 s before decoding fails, but replies need
// a margin: aim for ±0.1 s.
struct ClockLimits {
    double okMs = 100;      // |offset| up to this: fine
    double badMs = 500;     // over this: bad (between: warning)
    double dtWarnS = 0.5;   // |median DT| over this: warning ...
    double dtBadS = 1.0;    // ... over this: bad
    int dtMinCount = 10;    // decodes needed before DT counts
};

enum class ClockLevel { Unknown, Ok, Warn, Bad };

struct ClockInputs {
    std::optional<bool> daemonSynced;     // timedatectl NTPSynchronized
    std::optional<double> daemonOffsetMs; // chronyc tracking
    std::optional<double> ntpOffsetMs;    // our own SNTP measurement
    DtStats dt;
};

struct ClockVerdict {
    ClockLevel level = ClockLevel::Unknown;
    // Best estimate of how far the PC clock is off (positive = clock is fast),
    // if any measurement gives it.
    std::optional<double> clockErrorMs;
    enum class Reason { None, NotSynced, Offset, Dt } reason = Reason::None;
};

ClockVerdict assessClock(const ClockInputs& in, const ClockLimits& lim = {});

} // namespace ft8
