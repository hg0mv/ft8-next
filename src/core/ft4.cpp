// SPDX-License-Identifier: GPL-3.0-or-later
#include "ft4.hpp"

namespace ft8::ft4 {

Payload scramble(const Payload& p)
{
    Payload out{};
    for (int i = 0; i < kPayloadBits; ++i)
        out[i] = static_cast<uint8_t>((p[i] ^ xorBit(i)) & 1);
    return out;
}

Codeword encodeCodeword(const Payload& payload)
{
    return ft8::encodeCodeword(scramble(payload));
}

Tones codewordToTones(const Codeword& cw)
{
    Tones t{};
    t[0] = 0;
    t[kNumSymbols - 1] = 0;
    for (int g = 0; g < 4; ++g)
        for (int i = 0; i < 4; ++i)
            t[kSyncPos[g] + i] = static_cast<uint8_t>(kCostas[g][i]);
    for (int k = 0; k < kNumDataSymbols; ++k) {
        const int v = (cw[2 * k] << 1) | cw[2 * k + 1];
        t[dataSymbolIndex(k)] = static_cast<uint8_t>(kGrayMap[v]);
    }
    return t;
}

std::vector<float> synthesize(const Tones& tones, double baseFreq, int sampleRate)
{
    return synthesizeGfsk(tones.data(), kNumSymbols, kShape, baseFreq, sampleRate);
}

std::vector<std::complex<float>> synthesizeComplex(const Tones& tones, double baseFreq, int sampleRate)
{
    return synthesizeGfskComplex(tones.data(), kNumSymbols, kShape, baseFreq, sampleRate);
}

} // namespace ft8::ft4
