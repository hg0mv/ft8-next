// SPDX-License-Identifier: GPL-3.0-or-later
#include "synth.hpp"
#include <cmath>

namespace ft8 {
namespace {

// Frequency pulse of a Gaussian-filtered rectangular symbol (area 1).
// t is in units of symbol periods, centred on the symbol.
double gfskPulse(double bt, double t)
{
    const double c = M_PI * std::sqrt(2.0 / std::log(2.0));
    return 0.5 * (std::erf(c * bt * (t + 0.5)) - std::erf(c * bt * (t - 0.5)));
}

// Phase trajectory (radians) of a GFSK signal, one value per sample.
std::vector<double> phaseTrack(const uint8_t* tones, int nsym, const GfskShape& g, double baseFreq, int sampleRate)
{
    const int nsps = static_cast<int>(std::lround(g.symbolSec * sampleRate));
    const int n = nsym * nsps;

    std::vector<double> pulse(3 * nsps);
    for (int i = 0; i < 3 * nsps; ++i)
        pulse[i] = gfskPulse(g.bt, (i - 1.5 * nsps) / nsps);

    // Frequency deviation in tone units. dev[k] belongs to output sample k - nsps.
    // The first and last tones are extended by one symbol so the smoothing has
    // no dip at the edges.
    std::vector<double> dev(n + 2 * nsps, 0.0);
    auto addPulse = [&](int sym, double tone) {
        const int start = sym * nsps;
        for (int i = 0; i < 3 * nsps; ++i) {
            const int k = start + i;
            if (k >= 0 && k < static_cast<int>(dev.size()))
                dev[k] += tone * pulse[i];
        }
    };
    for (int s = 0; s < nsym; ++s)
        addPulse(s, tones[s]);
    addPulse(-1, tones[0]);
    addPulse(nsym, tones[nsym - 1]);

    std::vector<double> ph(n);
    double phase = 0.0;
    const double twoPi = 2.0 * M_PI;
    for (int i = 0; i < n; ++i) {
        ph[i] = phase;
        const double f = baseFreq + g.toneSpacing * dev[i + nsps];
        phase += twoPi * f / sampleRate;
        if (phase > twoPi)
            phase -= twoPi;
    }
    return ph;
}

} // namespace

std::vector<float> synthesizeGfsk(const uint8_t* tones, int nsym, const GfskShape& g, double baseFreq, int sampleRate)
{
    const auto ph = phaseTrack(tones, nsym, g, baseFreq, sampleRate);
    const int n = static_cast<int>(ph.size());
    std::vector<float> out(n);
    for (int i = 0; i < n; ++i)
        out[i] = static_cast<float>(std::sin(ph[i]));
    const int ramp = static_cast<int>(n / nsym * g.rampSymbols);   // raised-cosine ramps
    for (int i = 0; i < ramp; ++i) {
        const float w = static_cast<float>(0.5 * (1.0 - std::cos(M_PI * i / ramp)));
        out[i] *= w;
        out[n - 1 - i] *= w;
    }
    return out;
}

std::vector<std::complex<float>> synthesizeGfskComplex(const uint8_t* tones, int nsym, const GfskShape& g, double baseFreq,
                                                       int sampleRate)
{
    const auto ph = phaseTrack(tones, nsym, g, baseFreq, sampleRate);
    std::vector<std::complex<float>> out(ph.size());
    for (size_t i = 0; i < ph.size(); ++i)
        out[i] = {static_cast<float>(std::cos(ph[i])), static_cast<float>(std::sin(ph[i]))};
    return out;
}

std::vector<float> synthesize(const Tones& tones, double baseFreq, int sampleRate)
{
    return synthesizeGfsk(tones.data(), kNumSymbols, kFt8Shape, baseFreq, sampleRate);
}

std::vector<std::complex<float>> synthesizeComplex(const Tones& tones, double baseFreq, int sampleRate)
{
    return synthesizeGfskComplex(tones.data(), kNumSymbols, kFt8Shape, baseFreq, sampleRate);
}

} // namespace ft8
