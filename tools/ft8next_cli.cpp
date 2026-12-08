// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next command line tool: encode messages to WAV, decode WAV files,
// and run the built-in sensitivity benchmark.
#include "core/decoder.hpp"
#include "core/ft4.hpp"
#include "core/ft4decoder.hpp"
#include "core/message.hpp"
#include "core/synth.hpp"
#include "core/wav.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace ft8;

// FT8NEXT_MODE=ft4 switches every command to FT4.
static bool isFt4()
{
    static const bool v = [] {
        const char* m = std::getenv("FT8NEXT_MODE");
        return m && (std::string(m) == "ft4" || std::string(m) == "FT4");
    }();
    return v;
}

static int slotSamples() { return isFt4() ? ft4::kSlotSamples : kSlotSamples; }

// The FT8 or FT4 decoder, chosen by FT8NEXT_MODE.
struct AnyDecoder {
    Decoder d8;
    Ft4Decoder d4;
    void setOptions(const DecoderOptions& o)
    {
        d8.setOptions(o);
        d4.setOptions(o);
    }
    std::vector<Decode> decode(const float* x, int n, CallsignHashTable* h = nullptr)
    {
        return isFt4() ? d4.decode(x, n, h) : d8.decode(x, n, h);
    }
};

static int usage()
{
    std::fprintf(stderr,
                 "Usage:\n"
                 "  ft8next-cli tones \"MESSAGE\"\n"
                 "  ft8next-cli encode out.wav FREQ SNR_dB \"MESSAGE\" [\"MESSAGE2\" FREQ2 ...]\n"
                 "  ft8next-cli decode file.wav [...]\n"
                 "  ft8next-cli bench SNR_from SNR_to [trials]\n"
                 "  ft8next-cli noise SLOTS\n"
                 "FT8NEXT_MODE=ft4 selects FT4 for all commands.\n");
    return 2;
}

// Add white Gaussian noise so that SNR is measured in 2500 Hz bandwidth.
static void addNoise(std::vector<float>& x, double signalRms, double snrDb, std::mt19937& rng)
{
    // Signal power P = rms^2. Noise power in 2500 Hz = P / 10^(snr/10).
    // Total noise power over 6000 Hz (Nyquist) is scaled by 6000/2500.
    const double pSig = signalRms * signalRms;
    const double pNoise = pSig / std::pow(10.0, snrDb / 10.0) * (6000.0 / 2500.0);
    std::normal_distribution<double> n(0.0, std::sqrt(pNoise));
    for (auto& v : x)
        v += static_cast<float>(n(rng));
}

static std::vector<float> makeSlot(const std::vector<std::pair<std::string, double>>& msgs, double snrDb,
                                   std::mt19937& rng, double dt = 0.0)
{
    std::vector<float> slot(slotSamples(), 0.0f);
    const double amp = 0.1;
    for (const auto& [text, freq] : msgs) {
        auto p = packMessage(text);
        if (!p) {
            std::fprintf(stderr, "cannot encode: %s\n", text.c_str());
            std::exit(1);
        }
        const auto wave = isFt4() ? ft4::synthesize(ft4::payloadToTones(*p), freq) : synthesize(payloadToTones(*p), freq);
        const int start = static_cast<int>(((isFt4() ? ft4::kTxStartOffset : kTxStartOffset) + dt) * kSampleRate);
        for (int i = 0; i < static_cast<int>(wave.size()); ++i) {
            const int k = start + i;
            if (k >= 0 && k < static_cast<int>(slot.size()))
                slot[k] += static_cast<float>(amp * wave[i]);
        }
    }
    addNoise(slot, amp / std::sqrt(2.0), snrDb, rng);
    return slot;
}

int main(int argc, char** argv)
{
    if (argc < 2)
        return usage();
    const std::string cmd = argv[1];

    if (cmd == "tones" && argc == 3) {
        auto p = packMessage(argv[2]);
        if (!p) {
            std::fprintf(stderr, "cannot encode\n");
            return 1;
        }
        for (int b : *p)
            std::printf("%d", b);
        std::printf("\n");
        if (isFt4())
            for (int t : ft4::payloadToTones(*p))
                std::printf("%d", t);
        else
            for (int t : payloadToTones(*p))
                std::printf("%d", t);
        std::printf("\n%s\n", unpackMessage(*p).text.c_str());
        return 0;
    }
    if (cmd == "encode" && argc >= 6) {
        std::mt19937 rng(12345);
        std::vector<std::pair<std::string, double>> msgs;
        msgs.emplace_back(argv[5], std::atof(argv[3]));
        for (int i = 6; i + 1 < argc; i += 2)
            msgs.emplace_back(argv[i], std::atof(argv[i + 1]));
        const auto slot = makeSlot(msgs, std::atof(argv[4]), rng);
        return writeWav16(argv[2], slot, kSampleRate) ? 0 : 1;
    }
    if (cmd == "decode" && argc >= 3) {
        AnyDecoder dec;
        if (std::getenv("FT8NEXT_NO_AP")) {
            DecoderOptions o;
            o.apEnabled = false;
            dec.setOptions(o);
        }
        CallsignHashTable hashes;
        for (int i = 2; i < argc; ++i) {
            WavData w;
            std::string err;
            if (!readWav(argv[i], w, &err)) {
                std::fprintf(stderr, "%s: %s\n", argv[i], err.c_str());
                continue;
            }
            const auto audio = resample(w.samples, w.sampleRate, kSampleRate);
            const auto t0 = std::chrono::steady_clock::now();
            const auto res = dec.decode(audio.data(), static_cast<int>(audio.size()), &hashes);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            for (const auto& d : res)
                std::printf("%4.0f %5.1f %6.1f  %-24s%s\n", d.snr, d.dt, d.freq, d.text.c_str(),
                            d.apType ? (" a" + std::to_string(d.apType)).c_str() : "");
            std::fprintf(stderr, "%s: %zu decodes in %.0f ms\n", argv[i], res.size(), ms);
        }
        return 0;
    }
    if (cmd == "bench" && argc >= 4) {
        const double from = std::atof(argv[2]), to = std::atof(argv[3]);
        const int trials = argc >= 5 ? std::atoi(argv[4]) : 20;
        AnyDecoder dec;
        std::mt19937 rng(777);
        std::uniform_real_distribution<double> fr(300, 2700), dtd(isFt4() ? -0.4 : -0.8, isFt4() ? 0.8 : 1.2);
        // FT8NEXT_BENCH_AP: none (default) | cq | my | mydx | rr73 - which AP context the
        // decoder gets, and which kind of message is sent.
        const char* apEnv = std::getenv("FT8NEXT_BENCH_AP");
        const std::string apMode = apEnv ? apEnv : "none";
        std::printf("SNR(dB)  decoded/trials  (AP: %s)\n", apMode.c_str());
        for (double snr = from; snr >= to - 1e-9; snr -= 1.0) {
            int ok = 0;
            for (int t = 0; t < trials; ++t) {
                const std::string my = "HA" + std::to_string(t % 10) + "ABC";
                std::string msg = my + " K1JT FN42";
                DecoderOptions o;
                o.apEnabled = apMode != "none";
                o.apCq = apMode == "cq";
                if (apMode == "cq")
                    msg = "CQ " + my + " JN97";
                if (apMode == "my" || apMode == "mydx" || apMode == "rr73")
                    o.apMyCall = my;
                if (apMode == "mydx" || apMode == "rr73")
                    o.apDxCall = "K1JT";
                if (apMode == "rr73")
                    msg = my + " K1JT RR73";
                if (apMode == "mydx")
                    msg = my + " K1JT R-21";
                dec.setOptions(o);
                const double f = fr(rng), dt = dtd(rng);
                const auto slot = makeSlot({{msg, f}}, snr, rng, dt);
                const auto res = dec.decode(slot.data(), static_cast<int>(slot.size()));
                bool hit = false;
                for (const auto& d : res)
                    if (d.text == msg)
                        hit = true;
                ok += hit;
                if (!hit && std::getenv("FT8NEXT_BENCH_VERBOSE"))
                    std::printf("   miss: f=%.1f dt=%.2f (%zu other decodes)\n", f, dt, res.size());
            }
            std::printf("%6.1f   %d/%d\n", snr, ok, trials);
            std::fflush(stdout);
        }
        return 0;
    }
    if (cmd == "noise" && argc >= 3) {
        // False-decode check: pure noise slots should give no decodes.
        const int n = std::atoi(argv[2]);
        AnyDecoder dec;
        // FT8NEXT_AP="MYCALL DXCALL": noise test with every AP hypothesis active.
        if (const char* ap = std::getenv("FT8NEXT_AP")) {
            DecoderOptions o;
            std::string a = ap;
            const auto sp = a.find(' ');
            o.apMyCall = a.substr(0, sp);
            if (sp != std::string::npos)
                o.apDxCall = a.substr(sp + 1);
            dec.setOptions(o);
        }
        std::mt19937 rng(4242);
        std::normal_distribution<float> g(0.0f, 0.05f);
        int falses = 0;
        for (int i = 0; i < n; ++i) {
            std::vector<float> slot(slotSamples());
            for (auto& v : slot)
                v = g(rng);
            for (const auto& d : dec.decode(slot.data(), static_cast<int>(slot.size()))) {
                ++falses;
                std::printf("false decode: %s (snr %.0f, f %.1f)\n", d.text.c_str(), d.snr, d.freq);
            }
        }
        std::printf("%d false decodes in %d noise slots\n", falses, n);
        return 0;
    }
    return usage();
}
