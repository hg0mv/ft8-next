// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - PSK Reporter datagram builder (IPFIX over UDP, see
// https://pskreporter.info/pskdev.html). No networking here: the app sends
// the bytes.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ft8 {

struct PskSpot {
    std::string call;        // sender callsign as decoded
    std::string locator;     // empty if unknown
    uint32_t frequencyHz = 0;// RF frequency of the signal (dial + audio)
    int snr = 0;             // dB
    std::string mode = "FT8";
    uint32_t timeUtc = 0;    // Unix seconds of the reception
};

struct PskReceiver {
    std::string call;
    std::string locator;
    std::string software;    // e.g. "FT-8 Next 0.1.0"
    std::string antenna;     // optional
};

class PskReporterPacket {
public:
    // Sender layout. Full = callsign, frequency, sNR, iMD, mode,
    // informationSource, locator, flowStartSeconds (the page's 8-field form).
    // Basic = callsign, frequency, mode, informationSource, flowStartSeconds
    // (the page's sample, used by the unit test).
    enum class Layout { Full, Basic };

    // One datagram: header, templates (optional), receiver record, sender records.
    static std::vector<uint8_t> build(const PskReceiver& rx, const std::vector<PskSpot>& spots, uint32_t sendTime,
                                      uint32_t sequence, uint32_t observationId, bool withTemplates,
                                      Layout layout = Layout::Full);

    // Sender records per datagram that keep it well under a 1400-byte MTU.
    static constexpr int kMaxSpotsPerPacket = 50;
};

} // namespace ft8
