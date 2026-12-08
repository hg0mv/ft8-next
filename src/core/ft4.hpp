// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - FT4 channel definitions and encoding (public protocol constants).
//
// FT4 carries the same 77-bit messages as FT8, with the same CRC-14 and
// LDPC(174,91) code, but sends them as 4-GFSK (2 bits per symbol) at
// 20.833 Bd in 7.5 s periods:
//
//   R  S4  D29  S4  D29  S4  D29  S4  R      (105 symbols, 5.04 s)
//
// R = ramp symbol (tone 0), S4 = one of four 4x4 Costas sync groups.
// Before CRC and FEC the payload is XORed with a fixed pseudo-random
// sequence so that runs of zero bits (e.g. in CQ) do not reach the channel.
#pragma once
#include "protocol.hpp"
#include "synth.hpp"

#include <array>
#include <complex>
#include <cstdint>
#include <vector>

namespace ft8::ft4 {

constexpr int kSymbolSamples = 576;                       // 0.048 s at 12 kHz
constexpr double kSymbolSec = 0.048;
constexpr double kToneSpacing = 1.0 / kSymbolSec;         // 20.833 Hz
constexpr int kNumSymbols = 105;
constexpr int kNumDataSymbols = 87;
constexpr double kSlotSec = 7.5;
constexpr int kSlotSamples = 90000;                       // 7.5 s at 12 kHz
constexpr double kTxStartOffset = 0.5;                    // nominal start, seconds into the period
constexpr double kBandwidthHz = 4 * kToneSpacing;         // ~83 Hz occupied

constexpr int kCostas[4][4] = {{0, 1, 3, 2}, {1, 0, 2, 3}, {2, 3, 1, 0}, {3, 2, 0, 1}};
constexpr std::array<int, 4> kSyncPos{1, 34, 67, 100};
constexpr std::array<int, 4> kGrayMap{0, 1, 3, 2};
constexpr std::array<uint8_t, 10> kXorSequence{0x4A, 0x5E, 0x89, 0xB4, 0xB0, 0x8A, 0x79, 0x55, 0xBE, 0x28};

constexpr GfskShape kShape{kSymbolSec, kToneSpacing, 1.0, 1.0};   // whole ramp symbols

using Tones = std::array<uint8_t, kNumSymbols>;

// Bit i (0..76) of the scrambling sequence.
constexpr int xorBit(int i) { return (kXorSequence[i / 8] >> (7 - i % 8)) & 1; }

// Payload XOR scrambling sequence (its own inverse).
Payload scramble(const Payload& p);

// Payload -> 174-bit codeword (scrambled payload + CRC + parity).
Codeword encodeCodeword(const Payload& payload);

// Codeword -> 105 channel tones.
Tones codewordToTones(const Codeword& cw);

inline Tones payloadToTones(const Payload& p) { return codewordToTones(encodeCodeword(p)); }

// Index of the k-th data symbol (0..86) within the frame.
constexpr int dataSymbolIndex(int k) { return 5 + k + 4 * (k / 29); }

// Transmit waveform (amplitude 1.0) and the complex reference used for subtraction.
std::vector<float> synthesize(const Tones& tones, double baseFreq, int sampleRate = kSampleRate);
std::vector<std::complex<float>> synthesizeComplex(const Tones& tones, double baseFreq, int sampleRate = kSampleRate);

} // namespace ft8::ft4
