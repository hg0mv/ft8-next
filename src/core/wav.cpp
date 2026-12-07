// SPDX-License-Identifier: GPL-3.0-or-later
#include "wav.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace ft8 {
namespace {

template <typename T>
T readLe(const uint8_t* p)
{
    T v;
    std::memcpy(&v, p, sizeof(T));
    return v;   // Linux targets are little endian
}

} // namespace

bool readWav(const std::string& path, WavData& out, std::string* error)
{
    auto fail = [&](const char* msg) {
        if (error)
            *error = msg;
        return false;
    };
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return fail("cannot open file");
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0)
        return fail("not a RIFF/WAVE file");
    int fmt = 0, channels = 0, bits = 0;
    size_t pos = 12;
    while (pos + 8 <= d.size()) {
        const uint32_t len = readLe<uint32_t>(&d[pos + 4]);
        const uint8_t* body = &d[pos + 8];
        if (std::memcmp(&d[pos], "fmt ", 4) == 0 && len >= 16) {
            fmt = readLe<uint16_t>(body);
            channels = readLe<uint16_t>(body + 2);
            out.sampleRate = static_cast<int>(readLe<uint32_t>(body + 4));
            bits = readLe<uint16_t>(body + 14);
            if (fmt == 0xFFFE && len >= 26)
                fmt = readLe<uint16_t>(body + 24);
        } else if (std::memcmp(&d[pos], "data", 4) == 0) {
            if (channels <= 0)
                return fail("data before fmt chunk");
            const size_t avail = std::min<size_t>(len, d.size() - pos - 8);
            const int bps = bits / 8;
            const size_t frames = avail / (bps * channels);
            out.samples.resize(frames);
            for (size_t i = 0; i < frames; ++i) {
                const uint8_t* s = body + i * bps * channels;   // first channel
                if (fmt == 1 && bits == 16)
                    out.samples[i] = readLe<int16_t>(s) / 32768.0f;
                else if (fmt == 1 && bits == 32)
                    out.samples[i] = static_cast<float>(readLe<int32_t>(s) / 2147483648.0);
                else if (fmt == 3 && bits == 32)
                    out.samples[i] = readLe<float>(s);
                else
                    return fail("unsupported sample format");
            }
            return true;
        }
        pos += 8 + len + (len & 1);
    }
    return fail("no data chunk");
}

bool writeWav16(const std::string& path, const std::vector<float>& samples, int sampleRate)
{
    std::ofstream f(path, std::ios::binary);
    if (!f)
        return false;
    const uint32_t dataLen = static_cast<uint32_t>(samples.size() * 2);
    auto put32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto put16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    f.write("RIFF", 4);
    put32(36 + dataLen);
    f.write("WAVEfmt ", 8);
    put32(16);
    put16(1);
    put16(1);
    put32(static_cast<uint32_t>(sampleRate));
    put32(static_cast<uint32_t>(sampleRate * 2));
    put16(2);
    put16(16);
    f.write("data", 4);
    put32(dataLen);
    for (float s : samples) {
        const auto v = static_cast<int16_t>(std::lround(std::clamp(s, -1.0f, 1.0f) * 32767.0f));
        put16(static_cast<uint16_t>(v));
    }
    return static_cast<bool>(f);
}

std::vector<float> resample(const std::vector<float>& in, int fromRate, int toRate)
{
    if (fromRate == toRate)
        return in;
    const double ratio = double(toRate) / fromRate;
    const double cutoff = std::min(1.0, ratio) * 0.45;   // normalised to input rate
    const int taps = 32;
    const size_t outLen = static_cast<size_t>(in.size() * ratio);
    std::vector<float> out(outLen);
    for (size_t n = 0; n < outLen; ++n) {
        const double t = n / ratio;
        const long c = static_cast<long>(std::floor(t));
        double acc = 0;
        for (long k = c - taps + 1; k <= c + taps; ++k) {
            if (k < 0 || k >= static_cast<long>(in.size()))
                continue;
            const double x = t - k;
            const double sinc = x == 0 ? 2 * cutoff : std::sin(2 * M_PI * cutoff * x) / (M_PI * x);
            const double w = 0.5 * (1 + std::cos(M_PI * x / taps));
            acc += in[k] * sinc * w;
        }
        out[n] = static_cast<float>(acc);
    }
    return out;
}

} // namespace ft8
