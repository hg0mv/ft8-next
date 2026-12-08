// SPDX-License-Identifier: GPL-3.0-or-later
#include "decoder.hpp"
#include "ldpc.hpp"
#include "synth.hpp"

#include <fftw3.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <complex>
#include <mutex>
#include <thread>
#include <unordered_set>

namespace ft8 {
namespace {

using cf = std::complex<float>;

constexpr int kNfft1 = 192000;                 // full-slot FFT (0.0625 Hz bins)
constexpr int kDown = 60;                      // decimation to 200 Hz
constexpr int kNfft2 = kNfft1 / kDown;         // 3200-point baseband
constexpr int kBbRate = kSampleRate / kDown;   // 200 Hz
constexpr int kBbSps = kSymbolSamples / kDown; // 32 samples per symbol
constexpr double kDf1 = double(kSampleRate) / kNfft1;

constexpr int kSpecWin = kSymbolSamples;       // spectrogram window
constexpr int kSpecFft = 2 * kSymbolSamples;   // zero padded -> 3.125 Hz bins
constexpr int kSpecStep = kSymbolSamples / 4;  // quarter-symbol steps
constexpr double kSpecBinHz = double(kSampleRate) / kSpecFft;

constexpr float kLlrScale = 4.0f;          // soft-bit scaling, tuned on AWGN

constexpr float kOsdMaxDistance = 40.0f;   // soft distance limit for OSD results

// AP decoding.
constexpr float kApLlr = 4.0f * kLlrScale;  // confidence given to the assumed bits
constexpr int kApMinCostas = 5;             // weaker sync than this is not worth trying

// One AP hypothesis: payload bits that are assumed (-1 = unknown).
struct ApHyp {
    int type = 0;
    std::array<int8_t, kPayloadBits> v{};
    int known = 0;
};

// Acceptance limit on the soft distance between the decoded codeword and the
// unconstrained soft bits (see apDistance). Calibrated with the bench and
// noise commands of ft8next-cli: no false decodes in noise, most of the gain
// kept. Fully known messages have no CRC protection left, so they get a
// tighter limit.
float apMaxDistance(int type)
{
    static const float overrideAll = [] {
        const char* e = std::getenv("FT8NEXT_AP_MAXDIST");
        return e ? static_cast<float>(std::atof(e)) : -1.0f;
    }();
    if (overrideAll > 0)
        return overrideAll;
    // Partly known messages are still checked by the CRC; noise never passed it
    // in testing. True decodes: median ~45, 90 % below ~80.
    // Fully known messages: noise gives 278 +/- 30, true decodes median ~80,
    // 90 % below ~140.
    return type >= ApMyDxRrr ? 140.0f : 100.0f;
}

std::vector<ApHyp> buildApHypotheses(const DecoderOptions& o)
{
    std::vector<ApHyp> out;
    if (!o.apEnabled)
        return out;
    // Pack a template message and keep the given bit ranges (always i3 = 1).
    auto add = [&](int type, const std::string& text, std::initializer_list<std::pair<int, int>> ranges) {
        const auto p = packMessage(text);
        if (!p)
            return;
        if ((*p)[74] != 0 || (*p)[75] != 0 || (*p)[76] != 1)   // must be a standard (i3 = 1) message
            return;
        ApHyp h;
        h.type = type;
        h.v.fill(-1);
        for (auto [a, b] : ranges)
            for (int i = a; i <= b; ++i) {
                h.v[i] = static_cast<int8_t>((*p)[i]);
                ++h.known;
            }
        out.push_back(h);
    };
    const std::string my = o.apMyCall, dx = o.apDxCall;
    if (o.apCq)
        add(ApCq, "CQ K1ABC FN42", {{0, 28}, {74, 76}});
    if (!my.empty() && isStandardCallsign(my)) {
        add(ApMyCall, my + " K1ABC FN42", {{0, 28}, {74, 76}});
        if (!dx.empty() && isStandardCallsign(dx) && dx != my) {
            add(ApMyDx, my + " " + dx + " FN42", {{0, 57}, {74, 76}});
            add(ApMyDxRrr, my + " " + dx + " RRR", {{0, 76}});
            add(ApMyDx73, my + " " + dx + " 73", {{0, 76}});
            add(ApMyDxRr73, my + " " + dx + " RR73", {{0, 76}});
        }
    }
    return out;
}

// Soft distance of a codeword from the received soft bits: the sum of |llr|
// over bits where they disagree. Pure noise gives ~ 87 disagreements.
float apDistance(const Llr& llr, const Codeword& cw)
{
    float d = 0;
    for (int i = 0; i < 174; ++i)
        if ((llr[i] < 0) != (cw[i] != 0))
            d += std::abs(llr[i]);
    return d;
}

std::mutex& planMutex()
{
    static std::mutex m;
    return m;
}

int invGray(int tone)
{
    for (int v = 0; v < 8; ++v)
        if (kGrayMap[v] == tone)
            return v;
    return 0;
}

struct Candidate {
    int bin = 0;      // spectrogram bin of tone 0
    int step = 0;     // spectrogram step of symbol 0 (may be negative)
    float score = 0;
};

} // namespace

struct Decoder::Impl {
    fftwf_plan planFull = nullptr;   // r2c kNfft1
    fftwf_plan planSpec = nullptr;   // r2c kSpecFft
    fftwf_plan planBb = nullptr;     // c2c backward kNfft2
    float* fullIn = nullptr;
    fftwf_complex* fullOut = nullptr;
    std::vector<float> window;
    cf twiddle[8][kBbSps];
    int toneBit[8][3];

    Impl()
    {
        std::lock_guard<std::mutex> lock(planMutex());
        fullIn = fftwf_alloc_real(kNfft1);
        fullOut = fftwf_alloc_complex(kNfft1 / 2 + 1);
        planFull = fftwf_plan_dft_r2c_1d(kNfft1, fullIn, fullOut, FFTW_ESTIMATE);

        float* sIn = fftwf_alloc_real(kSpecFft);
        fftwf_complex* sOut = fftwf_alloc_complex(kSpecFft / 2 + 1);
        planSpec = fftwf_plan_dft_r2c_1d(kSpecFft, sIn, sOut, FFTW_ESTIMATE);
        fftwf_free(sIn);
        fftwf_free(sOut);

        fftwf_complex* bIn = fftwf_alloc_complex(kNfft2);
        fftwf_complex* bOut = fftwf_alloc_complex(kNfft2);
        planBb = fftwf_plan_dft_1d(kNfft2, bIn, bOut, FFTW_BACKWARD, FFTW_ESTIMATE);
        fftwf_free(bIn);
        fftwf_free(bOut);

        window.resize(kSpecWin);
        for (int i = 0; i < kSpecWin; ++i)
            window[i] = static_cast<float>(std::sin(M_PI * (i + 0.5) / kSpecWin));   // sine window
        for (int k = 0; k < 8; ++k)
            for (int m = 0; m < kBbSps; ++m)
                twiddle[k][m] = std::polar(1.0f, static_cast<float>(-2.0 * M_PI * k * m / kBbSps));
        for (int t = 0; t < 8; ++t) {
            const int v = invGray(t);
            toneBit[t][0] = (v >> 2) & 1;
            toneBit[t][1] = (v >> 1) & 1;
            toneBit[t][2] = v & 1;
        }
    }

    ~Impl()
    {
        std::lock_guard<std::mutex> lock(planMutex());
        fftwf_destroy_plan(planFull);
        fftwf_destroy_plan(planSpec);
        fftwf_destroy_plan(planBb);
        fftwf_free(fullIn);
        fftwf_free(fullOut);
    }

    // ---- 1. coarse search -------------------------------------------------
    std::vector<Candidate> findCandidates(const std::vector<float>& x, const DecoderOptions& opt)
    {
        const int nSteps = (kNfft1 - kSpecWin) / kSpecStep + 1;
        const int nBins = kSpecFft / 2;
        std::vector<float> power(static_cast<size_t>(nSteps) * nBins);
        {
            float* in = fftwf_alloc_real(kSpecFft);
            fftwf_complex* out = fftwf_alloc_complex(kSpecFft / 2 + 1);
            for (int s = 0; s < nSteps; ++s) {
                std::fill(in, in + kSpecFft, 0.0f);
                for (int i = 0; i < kSpecWin; ++i)
                    in[i] = x[s * kSpecStep + i] * window[i];
                fftwf_execute_dft_r2c(planSpec, in, out);
                float* row = &power[static_cast<size_t>(s) * nBins];
                for (int b = 0; b < nBins; ++b)
                    row[b] = out[b][0] * out[b][0] + out[b][1] * out[b][1];
            }
            fftwf_free(in);
            fftwf_free(out);
        }

        const int bMin = std::max(1, static_cast<int>(opt.minFreq / kSpecBinHz));
        const int bMax = std::min(nBins - 16, static_cast<int>(opt.maxFreq / kSpecBinHz));
        const int jMin = -12, jMax = 75;   // symbol-0 start: -1.0 s .. +3.0 s into the slot
        if (bMax <= bMin)
            return {};

        std::vector<float> best(bMax - bMin + 1, 0.0f);
        std::vector<int> bestStep(bMax - bMin + 1, 0);
        for (int b = bMin; b <= bMax; ++b) {
            for (int j = jMin; j <= jMax; ++j) {
                float sig = 0, other = 0;
                for (int g = 0; g < 3; ++g)
                    for (int i = 0; i < 7; ++i) {
                        const int row = j + 4 * (kSyncPos[g] + i);
                        if (row < 0 || row >= nSteps)
                            continue;
                        const float* p = &power[static_cast<size_t>(row) * nBins + b];
                        float tot = 0;
                        for (int k = 0; k < 8; ++k)
                            tot += p[2 * k];
                        const float s = p[2 * kCostas[i]];
                        sig += s;
                        other += tot - s;
                    }
                const float score = other > 0 ? sig / (other / 7.0f) : 0.0f;
                if (score > best[b - bMin]) {
                    best[b - bMin] = score;
                    bestStep[b - bMin] = j;
                }
            }
        }
        // Normalise by a robust baseline (40th percentile).
        std::vector<float> sorted = best;
        std::nth_element(sorted.begin(), sorted.begin() + sorted.size() * 2 / 5, sorted.end());
        const float base = std::max(1e-6f, sorted[sorted.size() * 2 / 5]);

        std::vector<Candidate> cands;
        for (int b = bMin; b <= bMax; ++b) {
            const float s = best[b - bMin] / base;
            if (s < opt.minSync)
                continue;
            const bool leftOk = b == bMin || best[b - bMin] >= best[b - bMin - 1];
            const bool rightOk = b == bMax || best[b - bMin] >= best[b - bMin + 1];
            if (!leftOk || !rightOk)
                continue;
            cands.push_back({b, bestStep[b - bMin], s});
        }
        std::sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& c) { return a.score > c.score; });
        if (static_cast<int>(cands.size()) > opt.maxCandidates)
            cands.resize(opt.maxCandidates);
        return cands;
    }

    // ---- 2. baseband + fine sync -------------------------------------------
    // Mix the band around f0 down to a 200 Hz complex signal, tone 0 at 0 Hz.
    void baseband(double f0, std::vector<cf>& bb) const
    {
        fftwf_complex* in = fftwf_alloc_complex(kNfft2);
        fftwf_complex* out = fftwf_alloc_complex(kNfft2);
        const int i0 = static_cast<int>(std::lround(f0 / kDf1));
        const double passLo = -12.5, passHi = 56.25, taper = 10.0;
        for (int k = -kNfft2 / 2; k < kNfft2 / 2; ++k) {
            const int idx = (k + kNfft2) % kNfft2;
            const int bin = i0 + k;
            const double f = k * kDf1;
            double w = 0.0;
            if (f >= passLo && f <= passHi)
                w = 1.0;
            else if (f > passLo - taper && f < passLo)
                w = 0.5 * (1 - std::cos(M_PI * (f - (passLo - taper)) / taper));
            else if (f > passHi && f < passHi + taper)
                w = 0.5 * (1 + std::cos(M_PI * (f - passHi) / taper));
            if (w > 0 && bin > 0 && bin < kNfft1 / 2) {
                in[idx][0] = static_cast<float>(fullOut[bin][0] * w);
                in[idx][1] = static_cast<float>(fullOut[bin][1] * w);
            } else {
                in[idx][0] = in[idx][1] = 0.0f;
            }
        }
        fftwf_execute_dft(planBb, in, out);
        bb.resize(kNfft2);
        const float norm = 1.0f / std::sqrt(static_cast<float>(kNfft1) * kNfft2);
        for (int i = 0; i < kNfft2; ++i)
            bb[i] = cf(out[i][0], out[i][1]) * norm;
        fftwf_free(in);
        fftwf_free(out);
    }

    cf symbolBin(const std::vector<cf>& bb, int start, int tone) const
    {
        cf acc{};
        for (int m = 0; m < kBbSps; ++m) {
            const int i = start + m;
            if (i >= 0 && i < kNfft2)
                acc += bb[i] * twiddle[tone][m];
        }
        return acc;
    }

    float syncPower(const std::vector<cf>& bb, int t0) const
    {
        float s = 0;
        for (int g = 0; g < 3; ++g)
            for (int i = 0; i < 7; ++i)
                s += std::abs(symbolBin(bb, t0 + kBbSps * (kSyncPos[g] + i), kCostas[i]));
        return s;
    }

    static void shiftFreq(const std::vector<cf>& in, double df, std::vector<cf>& out)
    {
        out.resize(in.size());
        const double w = -2.0 * M_PI * df / kBbRate;
        cf rot = std::polar(1.0f, static_cast<float>(w));
        cf ph(1.0f, 0.0f);
        for (size_t i = 0; i < in.size(); ++i) {
            out[i] = in[i] * ph;
            ph *= rot;
            if ((i & 255) == 0)
                ph /= std::abs(ph);
        }
    }

    // ---- 3. soft bits -----------------------------------------------------
    // Coherent nsym-symbol metrics: for each group of consecutive data symbols
    // test all tone combinations; bit metric = best(bit=1) - best(bit=0).
    void bitMetrics(const cf Z[kNumSymbols][8], int nsym, float metric[174]) const
    {
        for (int block = 0; block < 2; ++block) {
            const int firstData = block * 29;          // data symbol index
            int k = 0;
            while (k < 29) {
                const int n = std::min(nsym, 29 - k);
                const int combos = 1 << (3 * n);
                float best1[9], best0[9];
                std::fill(best1, best1 + 9, -1e30f);
                std::fill(best0, best0 + 9, -1e30f);
                for (int c = 0; c < combos; ++c) {
                    cf acc{};
                    for (int q = 0; q < n; ++q) {
                        const int tone = (c >> (3 * (n - 1 - q))) & 7;
                        acc += Z[dataSymbolIndex(firstData + k + q)][tone];
                    }
                    const float a = std::abs(acc);
                    for (int q = 0; q < n; ++q) {
                        const int tone = (c >> (3 * (n - 1 - q))) & 7;
                        for (int b = 0; b < 3; ++b) {
                            const int idx = 3 * q + b;
                            if (toneBit[tone][b]) {
                                if (a > best1[idx]) best1[idx] = a;
                            } else if (a > best0[idx])
                                best0[idx] = a;
                        }
                    }
                }
                for (int q = 0; q < n; ++q)
                    for (int b = 0; b < 3; ++b)
                        metric[3 * (firstData + k + q) + b] = best1[3 * q + b] - best0[3 * q + b];
                k += n;
            }
        }
    }

    static void toLlr(const float metric[174], float scale, Llr& llr)
    {
        double sum2 = 0;
        for (int i = 0; i < 174; ++i)
            sum2 += double(metric[i]) * metric[i];
        const float sigma = static_cast<float>(std::sqrt(sum2 / 174.0));
        const float k = sigma > 0 ? scale / sigma : 0.0f;
        for (int i = 0; i < 174; ++i)
            llr[i] = -metric[i] * k;   // metric > 0 means bit 1; LLR > 0 means bit 0
    }
};

// ---------------------------------------------------------------------------

Decoder::Decoder(DecoderOptions opt) : opt_(opt), d_(std::make_unique<Impl>()){}
Decoder::~Decoder() = default;

std::vector<Decode> Decoder::decode(const float* samples, int count, CallsignHashTable* hashes)
{
    std::vector<float> x(kNfft1, 0.0f);
    std::copy(samples, samples + std::min(count, kSlotSamples), x.begin());

    std::vector<Decode> results;
    std::unordered_set<std::string> seen;
    std::mutex resultMutex;

    const int nThreads = opt_.threads > 0 ? opt_.threads : std::max(1u, std::thread::hardware_concurrency());
    const std::vector<ApHyp> apHyps = buildApHypotheses(opt_);
    static const bool apDebug = std::getenv("FT8NEXT_AP_DEBUG") != nullptr;

    for (int pass = 1; pass <= opt_.passes; ++pass) {
        // Full-slot spectrum of the (residual) signal.
        std::copy(x.begin(), x.end(), d_->fullIn);
        fftwf_execute(d_->planFull);

        const auto cands = d_->findCandidates(x, opt_);
        struct Found {
            Decode dec;
            Tones tones;
            double f0;
            double t0;    // seconds from slot start
        };
        std::vector<Found> found;
        std::atomic<size_t> next{0};

        auto worker = [&] {
            std::vector<cf> bb, sh, best;
            for (;;) {
                const size_t ci = next.fetch_add(1);
                if (ci >= cands.size())
                    break;
                const Candidate& c = cands[ci];
                const double fCoarse = c.bin * kSpecBinHz;
                d_->baseband(fCoarse, bb);

                // Fine sync: frequency in 0.5 Hz then 0.1 Hz steps, time in 5 ms steps.
                const int tc = c.step * kSpecStep / kDown;
                double bestDf = 0;
                int bestT = tc;
                float bestS = -1;
                auto search = [&](double dfLo, double dfHi, double dfStep, int tLo, int tHi) {
                    for (double df = dfLo; df <= dfHi + 1e-9; df += dfStep) {
                        Impl::shiftFreq(bb, df, sh);
                        for (int t = tLo; t <= tHi; ++t) {
                            const float s = d_->syncPower(sh, t);
                            if (s > bestS) {
                                bestS = s;
                                bestDf = df;
                                bestT = t;
                            }
                        }
                    }
                };
                search(-2.5, 2.5, 0.5, tc - 10, tc + 10);
                const double df1 = bestDf;
                const int t1 = bestT;
                search(df1 - 0.4, df1 + 0.4, 0.1, t1 - 2, t1 + 2);
                Impl::shiftFreq(bb, bestDf, best);

                cf Z[kNumSymbols][8];
                for (int s = 0; s < kNumSymbols; ++s)
                    for (int k = 0; k < 8; ++k)
                        Z[s][k] = d_->symbolBin(best, bestT + kBbSps * s, k);

                // Quick sync sanity: how many Costas symbols are the strongest tone?
                int costasHits = 0;
                for (int g = 0; g < 3; ++g)
                    for (int i = 0; i < 7; ++i) {
                        const int s = kSyncPos[g] + i;
                        int arg = 0;
                        for (int k = 1; k < 8; ++k)
                            if (std::norm(Z[s][k]) > std::norm(Z[s][arg]))
                                arg = k;
                        costasHits += arg == kCostas[i];
                    }
                if (costasHits < 4)
                    continue;

                LdpcResult r;
                float metric[174];
                Llr llr;
                for (int nsym : {1, 2, 3}) {
                    d_->bitMetrics(Z, nsym, metric);
                    Impl::toLlr(metric, kLlrScale, llr);
                    r = ldpcDecode(llr, opt_.ldpcIterations);
                    if (r.ok)
                        break;
                }
                if (!r.ok && costasHits >= 10) {
                    // Fall back to ordered-statistics decoding on the 2-symbol metrics.
                    d_->bitMetrics(Z, 2, metric);
                    Impl::toLlr(metric, kLlrScale, llr);
                    float dist = 0;
                    r = osdDecode(llr, 16, &dist);
                    if (r.ok && dist > kOsdMaxDistance)
                        r.ok = false;
                }
                int apType = 0;
                if (!r.ok && costasHits >= kApMinCostas && !apHyps.empty()) {
                    // A priori decoding: pin the assumed bits and decode the rest.
                    d_->bitMetrics(Z, 2, metric);
                    Llr base;
                    Impl::toLlr(metric, kLlrScale, base);
                    for (const ApHyp& h : apHyps) {
                        LdpcResult ar;
                        if (h.known == kPayloadBits) {
                            // Everything is known: just test the expected codeword.
                            Payload p{};
                            for (int i = 0; i < kPayloadBits; ++i)
                                p[i] = static_cast<uint8_t>(h.v[i]);
                            ar.bits = encodeCodeword(p);
                            ar.ok = true;
                        } else {
                            Llr a = base;
                            for (int i = 0; i < kPayloadBits; ++i)
                                if (h.v[i] >= 0)
                                    a[i] = h.v[i] ? -kApLlr : kApLlr;
                            ar = ldpcDecode(a, opt_.ldpcIterations);
                            if (!ar.ok)
                                ar = osdDecode(a, 16, nullptr);
                            if (ar.ok)
                                for (int i = 0; i < kPayloadBits; ++i)
                                    if (h.v[i] >= 0 && ar.bits[i] != h.v[i])
                                        ar.ok = false;
                        }
                        if (!ar.ok)
                            continue;
                        const float dist = apDistance(base, ar.bits);
                        if (apDebug)
                            std::fprintf(stderr, "AP%d dist %.1f costas %d f %.1f\n", h.type, dist, costasHits, fCoarse);
                        if (dist > apMaxDistance(h.type) || r.ok)
                            continue;
                        r = ar;
                        apType = h.type;
                        if (!apDebug)
                            break;
                    }
                }
                if (!r.ok)
                    continue;

                Payload payload{};
                std::copy(r.bits.begin(), r.bits.begin() + kPayloadBits, payload.begin());
                if (std::all_of(payload.begin(), payload.end(), [](uint8_t b) { return b == 0; }))
                    continue;
                const Tones tones = payloadToTones(payload);

                // Reject decodes whose re-encoded tones disagree with most symbols.
                int symErrors = 0;
                double psig = 0, pnoise = 0;
                int nNoise = 0;
                for (int s = 0; s < kNumSymbols; ++s) {
                    int arg = 0;
                    for (int k = 0; k < 8; ++k) {
                        if (std::norm(Z[s][k]) > std::norm(Z[s][arg]))
                            arg = k;
                        if (k == tones[s])
                            psig += std::norm(Z[s][k]);
                        else if (std::abs(k - tones[s]) > 1) {
                            pnoise += std::norm(Z[s][k]);
                            ++nNoise;
                        }
                    }
                    symErrors += arg != tones[s];
                }
                if (symErrors > 50)
                    continue;
                psig /= kNumSymbols;
                pnoise = nNoise ? pnoise / nNoise : 1e-12;
                const double ratio = std::max(psig / std::max(pnoise, 1e-20) - 1.0, 1e-4);
                // Bin bandwidth is 6.25 Hz; reference bandwidth 2500 Hz.
                const float snr = static_cast<float>(10.0 * std::log10(ratio) - 10.0 * std::log10(2500.0 / kToneSpacing));

                const DecodedMessage msg = unpackMessage(payload, hashes);
                Found f;
                f.dec.text = msg.text;
                f.dec.type = msg.type;
                f.dec.snr = std::max(-30.0f, std::round(snr));
                f.f0 = std::lround(fCoarse / kDf1) * kDf1 + bestDf;
                f.t0 = double(bestT) / kBbRate;
                f.dec.freq = static_cast<float>(f.f0);
                f.dec.dt = static_cast<float>(f.t0 - kTxStartOffset);
                f.dec.syncScore = c.score;
                f.dec.pass = pass;
                f.dec.apType = apType;
                f.dec.payload = payload;
                f.tones = tones;
                std::lock_guard<std::mutex> lock(resultMutex);
                found.push_back(std::move(f));
            }
        };
        std::vector<std::thread> pool;
        for (int i = 0; i < nThreads; ++i)
            pool.emplace_back(worker);
        for (auto& t : pool)
            t.join();

        // Keep new, unique messages (strongest copy) and subtract them.
        std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.dec.snr > b.dec.snr; });
        int newCount = 0;
        for (auto& f : found) {
            if (!seen.insert(f.dec.text).second)
                continue;
            ++newCount;
            subtract(x, f.tones, f.f0, f.t0);
            results.push_back(f.dec);
        }
        if (newCount == 0)
            break;
    }
    std::sort(results.begin(), results.end(), [](const Decode& a, const Decode& b) { return a.freq < b.freq; });
    return results;
}

// Remove a decoded signal: estimate its slowly varying complex amplitude
// against a unit reference waveform and subtract the reconstruction.
void subtractSignal(std::vector<float>& x, const Tones& tones, double f0, double t0);

void Decoder::subtract(std::vector<float>& x, const Tones& tones, double f0, double t0)
{
    subtractSignal(x, tones, f0, t0);
}

void subtractSignal(std::vector<float>& x, const Tones& tones, double f0, double t0)
{
    const auto ref = synthesizeComplex(tones, f0, kSampleRate);
    const int n = static_cast<int>(ref.size());
    const int nominal = static_cast<int>(std::lround(t0 * kSampleRate));

    // Refine timing to the sample (baseband resolution is 60 samples).
    int bestOff = nominal;
    double bestMag = -1;
    for (int off = nominal - 36; off <= nominal + 36; off += 4) {
        std::complex<double> acc{};
        for (int i = 0; i < n; i += 3) {
            const int k = off + i;
            if (k >= 0 && k < static_cast<int>(x.size()))
                acc += double(x[k]) * std::conj(std::complex<double>(ref[i]));
        }
        if (std::abs(acc) > bestMag) {
            bestMag = std::abs(acc);
            bestOff = off;
        }
    }

    std::vector<std::complex<float>> prod(n);
    for (int i = 0; i < n; ++i) {
        const int k = bestOff + i;
        prod[i] = (k >= 0 && k < static_cast<int>(x.size())) ? x[k] * std::conj(ref[i]) : std::complex<float>{};
    }
    // Moving average (window ~ 2 symbols) via prefix sums.
    const int half = kSymbolSamples;
    std::vector<std::complex<double>> pre(n + 1);
    for (int i = 0; i < n; ++i)
        pre[i + 1] = pre[i] + std::complex<double>(prod[i]);
    for (int i = 0; i < n; ++i) {
        const int a = std::max(0, i - half), b = std::min(n, i + half);
        const std::complex<double> env = (pre[b] - pre[a]) / double(b - a);
        const int k = bestOff + i;
        if (k >= 0 && k < static_cast<int>(x.size()))
            x[k] -= static_cast<float>(2.0 * std::real(std::complex<double>(ref[i]) * env));
    }
}

} // namespace ft8
