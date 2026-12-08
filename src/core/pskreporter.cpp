// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/pskreporter.hpp"

#include <algorithm>

namespace ft8 {
namespace {

constexpr uint32_t kEnterprise = 30351;   // PSK Reporter's IANA enterprise number
constexpr uint16_t kRxTemplate = 0x9992;
constexpr uint16_t kTxTemplate = 0x9993;
constexpr uint16_t kVariable = 0xFFFF;

struct Writer {
    std::vector<uint8_t> b;
    void u8(uint8_t v) { b.push_back(v); }
    void u16(uint16_t v)
    {
        u8(static_cast<uint8_t>(v >> 8));
        u8(static_cast<uint8_t>(v));
    }
    void u32(uint32_t v)
    {
        u16(static_cast<uint16_t>(v >> 16));
        u16(static_cast<uint16_t>(v));
    }
    void str(const std::string& s)
    {
        const size_t n = std::min<size_t>(s.size(), 254);
        u8(static_cast<uint8_t>(n));
        b.insert(b.end(), s.begin(), s.begin() + static_cast<long>(n));
    }
    void pad4(size_t from)
    {
        while ((b.size() - from) % 4)
            u8(0);
    }
    void patchLength(size_t at)   // 16-bit length of the set starting at 'at'
    {
        const size_t len = b.size() - at;
        b[at + 2] = static_cast<uint8_t>(len >> 8);
        b[at + 3] = static_cast<uint8_t>(len);
    }
    // Enterprise field specifier (8 bytes).
    void field(uint16_t id, uint16_t len)
    {
        u16(static_cast<uint16_t>(0x8000 | id));
        u16(len);
        u32(kEnterprise);
    }
};

} // namespace

std::vector<uint8_t> PskReporterPacket::build(const PskReceiver& rx, const std::vector<PskSpot>& spots,
                                              uint32_t sendTime, uint32_t sequence, uint32_t observationId,
                                              bool withTemplates, Layout layout)
{
    const bool antenna = !rx.antenna.empty();
    Writer w;
    // Message header; length patched at the end.
    w.u16(10);
    w.u16(0);
    w.u32(sendTime);
    w.u32(sequence);
    w.u32(observationId);

    if (withTemplates) {
        // Receiver: options template set (3) with one scope field.
        size_t at = w.b.size();
        w.u16(3);
        w.u16(0);
        w.u16(kRxTemplate);
        w.u16(antenna ? 4 : 3);
        w.u16(1);
        w.field(2, kVariable);    // receiverCallsign
        w.field(4, kVariable);    // receiverLocator
        w.field(8, kVariable);    // decodingSoftware
        if (antenna)
            w.field(9, kVariable);   // antennaInformation
        w.pad4(at);
        w.patchLength(at);

        // Sender: template set (2).
        at = w.b.size();
        w.u16(2);
        w.u16(0);
        w.u16(kTxTemplate);
        w.u16(layout == Layout::Full ? 8 : 5);
        w.field(1, kVariable);    // senderCallsign
        w.field(5, 4);            // frequency
        if (layout == Layout::Full) {
            w.field(6, 1);        // sNR
            w.field(7, 1);        // iMD
        }
        w.field(10, kVariable);   // mode
        w.field(11, 1);           // informationSource
        if (layout == Layout::Full)
            w.field(3, kVariable);   // senderLocator
        w.u16(150);               // flowStartSeconds (IANA element, no enterprise)
        w.u16(4);
        w.pad4(at);
        w.patchLength(at);
    }

    // Receiver record (required in every datagram).
    size_t at = w.b.size();
    w.u16(kRxTemplate);
    w.u16(0);
    w.str(rx.call);
    w.str(rx.locator);
    w.str(rx.software);
    if (antenna)
        w.str(rx.antenna);
    w.pad4(at);
    w.patchLength(at);

    if (!spots.empty()) {
        at = w.b.size();
        w.u16(kTxTemplate);
        w.u16(0);
        for (const auto& s : spots) {
            w.str(s.call);
            w.u32(s.frequencyHz);
            if (layout == Layout::Full) {
                w.u8(static_cast<uint8_t>(static_cast<int8_t>(std::clamp(s.snr, -128, 127))));
                w.u8(0x80);   // iMD unknown (int8 minimum)
            }
            w.str(s.mode);
            w.u8(1);          // informationSource: automatically extracted
            if (layout == Layout::Full)
                w.str(s.locator);
            w.u32(s.timeUtc);
        }
        w.pad4(at);
        w.patchLength(at);
    }

    const size_t len = w.b.size();
    w.b[2] = static_cast<uint8_t>(len >> 8);
    w.b[3] = static_cast<uint8_t>(len);
    return w.b;
}

} // namespace ft8
