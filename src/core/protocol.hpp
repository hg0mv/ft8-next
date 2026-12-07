// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - FT8 channel definitions (public protocol constants).
#pragma once
#include <array>
#include <cstdint>

namespace ft8 {

constexpr int kSampleRate = 12000;         // internal audio rate (Hz)
constexpr int kSymbolSamples = 1920;       // 0.160 s per symbol
constexpr double kToneSpacing = 6.25;      // Hz
constexpr int kNumSymbols = 79;            // S7 D29 S7 D29 S7
constexpr int kNumDataSymbols = 58;
constexpr int kSlotSamples = 15 * kSampleRate;
constexpr double kTxStartOffset = 0.5;     // nominal start, seconds into slot
constexpr int kPayloadBits = 77;
constexpr int kCrcBits = 14;

constexpr std::array<int, 7> kCostas{3, 1, 4, 0, 6, 5, 2};
constexpr std::array<int, 8> kGrayMap{0, 1, 3, 2, 5, 6, 4, 7};
constexpr std::array<int, 3> kSyncPos{0, 36, 72};

using Payload = std::array<uint8_t, kPayloadBits>;   // one bit per element
using Codeword = std::array<uint8_t, 174>;
using Tones = std::array<uint8_t, kNumSymbols>;

// 14-bit CRC (poly 0x2757) of the 77 payload bits zero-extended to 82 bits.
uint16_t crc14(const Payload& payload);

// Payload -> 174-bit LDPC codeword (77 payload + 14 CRC + 83 parity).
Codeword encodeCodeword(const Payload& payload);

// Codeword -> 79 channel tones (Costas sync + Gray-mapped data).
Tones codewordToTones(const Codeword& cw);

inline Tones payloadToTones(const Payload& p) { return codewordToTones(encodeCodeword(p)); }

// Index of the k-th data symbol (0..57) within the 79-symbol frame.
constexpr int dataSymbolIndex(int k) { return k < 29 ? 7 + k : 43 + (k - 29); }

} // namespace ft8
