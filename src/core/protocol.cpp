// SPDX-License-Identifier: GPL-3.0-or-later
#include "protocol.hpp"
#include "ldpc_tables.hpp"

namespace ft8 {

uint16_t crc14(const Payload& payload)
{
    constexpr uint16_t poly = 0x2757;
    uint16_t reg = 0;
    for (int i = 0; i < 82; ++i) {
        const int bit = i < kPayloadBits ? payload[i] : 0;
        const int top = ((reg >> 13) & 1) ^ bit;
        reg = static_cast<uint16_t>((reg << 1) & 0x3fff);
        if (top)
            reg ^= poly;
    }
    return reg & 0x3fff;
}

Codeword encodeCodeword(const Payload& payload)
{
    Codeword cw{};
    for (int i = 0; i < kPayloadBits; ++i)
        cw[i] = payload[i] & 1;
    const uint16_t crc = crc14(payload);
    for (int i = 0; i < kCrcBits; ++i)
        cw[kPayloadBits + i] = (crc >> (kCrcBits - 1 - i)) & 1;
    for (int r = 0; r < kLdpcM; ++r) {
        int acc = 0;
        for (int j = 0; j < kLdpcK; ++j)
            if (kLdpcGenerator[r][j / 8] & (0x80 >> (j % 8)))
                acc ^= cw[j];
        cw[kLdpcK + r] = static_cast<uint8_t>(acc);
    }
    return cw;
}

Tones codewordToTones(const Codeword& cw)
{
    Tones t{};
    for (int s : kSyncPos)
        for (int i = 0; i < 7; ++i)
            t[s + i] = static_cast<uint8_t>(kCostas[i]);
    for (int k = 0; k < kNumDataSymbols; ++k) {
        const int v = (cw[3 * k] << 2) | (cw[3 * k + 1] << 1) | cw[3 * k + 2];
        t[dataSymbolIndex(k)] = static_cast<uint8_t>(kGrayMap[v]);
    }
    return t;
}

} // namespace ft8
