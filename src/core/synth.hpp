// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - GFSK waveform synthesis for FT8 transmission.
#pragma once
#include "protocol.hpp"
#include <complex>
#include <vector>

namespace ft8 {

// GFSK waveform shape of one mode.
struct GfskShape {
    double symbolSec;     // symbol period
    double toneSpacing;   // Hz
    double bt;            // Gaussian filter bandwidth-time product
    double rampSymbols;   // raised-cosine on/off ramp length, in symbols
};
constexpr GfskShape kFt8Shape{0.16, kToneSpacing, 2.0, 0.125};

// Generic continuous-phase GFSK, amplitude 1.0, tone 0 at baseFreq.
std::vector<float> synthesizeGfsk(const uint8_t* tones, int nsym, const GfskShape& g, double baseFreq, int sampleRate);
// Unit-amplitude complex reference exp(j*phase), no ramps.
std::vector<std::complex<float>> synthesizeGfskComplex(const uint8_t* tones, int nsym, const GfskShape& g, double baseFreq,
                                                       int sampleRate);

// Continuous-phase GFSK (BT = 2) waveform at kSampleRate, amplitude 1.0.
// baseFreq is the frequency of tone 0 in Hz. Returns 79*1920 samples with
// short raised-cosine ramps at both ends to keep the spectrum clean.
std::vector<float> synthesize(const Tones& tones, double baseFreq, int sampleRate = kSampleRate);

// Unit-amplitude complex GFSK reference exp(j*phase) without ramps, used by
// the decoder for signal subtraction.
std::vector<std::complex<float>> synthesizeComplex(const Tones& tones, double baseFreq, int sampleRate = kSampleRate);

} // namespace ft8
