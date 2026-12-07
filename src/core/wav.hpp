// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - minimal WAV reader / writer (PCM16 / float32, mono or stereo).
#pragma once
#include <string>
#include <vector>

namespace ft8 {

struct WavData {
    int sampleRate = 0;
    std::vector<float> samples;   // mono, -1..1
};

bool readWav(const std::string& path, WavData& out, std::string* error = nullptr);
bool writeWav16(const std::string& path, const std::vector<float>& samples, int sampleRate);

// Simple windowed-sinc resampler (used for files not recorded at 12 kHz).
std::vector<float> resample(const std::vector<float>& in, int fromRate, int toRate);

} // namespace ft8
