// SPDX-License-Identifier: GPL-3.0-or-later
#include "ft4decoder.hpp"
#include "ap.hpp"
#include "ft4.hpp"
#include "ldpc.hpp"

#include <fftw3.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <unordered_set>

namespace ft8 {
using namespace detail;
namespace {

using cf = std::complex<float>;
namespace f4 = ft4;

constexpr int kNfft1 = f4::kSlotSamples;           // 90000: 0.133 Hz bins
constexpr int kDown = 18;                          // decimation to 666.7 Hz
constexpr int kNfft2 = kNfft1 / kDown;             // 5000-point baseband
constexpr double kBbRate = double(kSampleRate) / kDown;
constexpr int kBbSps = f4::kSymbolSamples / kDown; // 32 samples per symbol
constexpr double kDf1 = double(kSampleRate) / kNfft1;

constexpr int kSpecWin = f4::kSymbolSamples;
constexpr int kSpecFft = 2 * f4::kSymbolSamples;   // half-tone bins (10.4 Hz)
constexpr int kSpecStep = f4::kSymbolSamples / 4;
constexpr double kSpecBinHz = double(kSampleRate) / kSpecFft;

constexpr float kOsdMaxDistance = 40.0f;
// Only 16 sync symbols: the coarse score is noisier than FT8's, so accept
// weaker peaks and let the coherent fine sync sort them out.
constexpr int kMaxNsym = 4;        // coherent metrics over 1..4 symbols
constexpr float kSyncRelax = 0.75f;
constexpr int kMinCostas = 3;      // of 16 sync symbols
constexpr int kOsdMinCostas = 8;
constexpr int kApMinCostas = 4;

std::mutex& planMutex()
{
    static std::mutex m;
    return m;
}

struct Candidate {
    int bin = 0;
    int step = 0;
    float score = 0;
};

} // namespace

struct Ft4Decoder::Impl {
    fftwf_plan planFull = nullptr;
    fftwf_plan planSpec = nullptr;
    fftwf_plan planBb = nullptr;
    float* fullIn = nullptr;
    fftwf_complex* fullOut = nullptr;
    std::vector<float> window;
    cf twiddle[4][kBbSps];
    int toneBit[4][2];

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
            window[i] = static_cast<float>(std::sin(M_PI * (i + 0.5) / kSpecWin));
        for (int k = 0; k < 4; ++k)
            for (int m = 0; m < kBbSps; ++m)
                twiddle[k][m] = std::polar(1.0f, static_cast<float>(-2.0 * M_PI * k * m / kBbSps));
        for (int t = 0; t < 4; ++t) {
            int v = 0;
            for (int i = 0; i < 4; ++i)
                if (f4::kGrayMap[i] == t)
                    v = i;
            toneBit[t][0] = (v >> 1) & 1;
            toneBit[t][1] = v & 1;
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
        const int bMax = std::min(nBins - 8, static_cast<int>(opt.maxFreq / kSpecBinHz));
        // Start of the ramp symbol: -0.5 s .. +2.0 s into the period (dt -1.0 .. +1.5).
        const int jMin = -42, jMax = 166;
        if (bMax <= bMin)
            return {};

        std::vector<float> best(bMax - bMin + 1, 0.0f);
        std::vector<int> bestStep(bMax - bMin + 1, 0);
        for (int b = bMin; b <= bMax; ++b) {
            for (int j = jMin; j <= jMax; ++j) {
                float sig = 0, other = 0;
                for (int g = 0; g < 4; ++g)
                    for (int i = 0; i < 4; ++i) {
                        const int row = j + 4 * (f4::kSyncPos[g] + i);
                        if (row < 0 || row >= nSteps)
                            continue;
                        const float* p = &power[static_cast<size_t>(row) * nBins + b];
                        const float tot = p[0] + p[2] + p[4] + p[6];
                        const float s = p[2 * f4::kCostas[g][i]];
                        sig += s;
                        other += tot - s;
                    }
                const float score = other > 0 ? sig / (other / 3.0f) : 0.0f;
                if (score > best[b - bMin]) {
                    best[b - bMin] = score;
                    bestStep[b - bMin] = j;
                }
            }
        }
        std::vector<float> sorted = best;
        std::nth_element(sorted.begin(), sorted.begin() + sorted.size() * 2 / 5, sorted.end());
        const float base = std::max(1e-6f, sorted[sorted.size() * 2 / 5]);

        std::vector<Candidate> cands;
        for (int b = bMin; b <= bMax; ++b) {
            const float s = best[b - bMin] / base;
            if (s < opt.minSync * kSyncRelax)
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

    void baseband(double f0, std::vector<cf>& bb) const
    {
        fftwf_complex* in = fftwf_alloc_complex(kNfft2);
        fftwf_complex* out = fftwf_alloc_complex(kNfft2);
        const int i0 = static_cast<int>(std::lround(f0 / kDf1));
        const double passLo = -0.6 * f4::kToneSpacing, passHi = 3.6 * f4::kToneSpacing, taper = 15.0;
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
        for (int g = 0; g < 4; ++g)
            for (int i = 0; i < 4; ++i)
                s += std::abs(symbolBin(bb, t0 + kBbSps * (f4::kSyncPos[g] + i), f4::kCostas[g][i]));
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

    // Coherent nsym-symbol metrics over each 29-symbol data block.
    void bitMetrics(const cf Z[f4::kNumSymbols][4], int nsym, float metric[174]) const
    {
        for (int block = 0; block < 3; ++block) {
            const int firstData = block * 29;
            int k = 0;
            while (k < 29) {
                const int n = std::min(nsym, 29 - k);
                const int combos = 1 << (2 * n);
                float best1[12], best0[12];
                std::fill(best1, best1 + 12, -1e30f);
                std::fill(best0, best0 + 12, -1e30f);
                for (int c = 0; c < combos; ++c) {
                    cf acc{};
                    for (int q = 0; q < n; ++q) {
                        const int tone = (c >> (2 * (n - 1 - q))) & 3;
                        acc += Z[f4::dataSymbolIndex(firstData + k + q)][tone];
                    }
                    const float a = std::abs(acc);
                    for (int q = 0; q < n; ++q) {
                        const int tone = (c >> (2 * (n - 1 - q))) & 3;
                        for (int b = 0; b < 2; ++b) {
                            const int idx = 2 * q + b;
                            if (toneBit[tone][b]) {
                                if (a > best1[idx]) best1[idx] = a;
                            } else if (a > best0[idx])
                                best0[idx] = a;
                        }
                    }
                }
                for (int q = 0; q < n; ++q)
                    for (int b = 0; b < 2; ++b)
                        metric[2 * (firstData + k + q) + b] = best1[2 * q + b] - best0[2 * q + b];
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
            llr[i] = -metric[i] * k;
    }
};

namespace {

// Remove a decoded FT4 signal (see the FT8 subtractSignal for the method).
void subtractFt4(std::vector<float>& x, const f4::Tones& tones, double f0, double t0)
{
    const auto ref = f4::synthesizeComplex(tones, f0, kSampleRate);
    const int n = static_cast<int>(ref.size());
    const int nominal = static_cast<int>(std::lround(t0 * kSampleRate));

    int bestOff = nominal;
    double bestMag = -1;
    for (int off = nominal - 12; off <= nominal + 12; off += 2) {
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

    std::vector<std::complex<double>> pre(n + 1);
    for (int i = 0; i < n; ++i) {
        const int k = bestOff + i;
        const std::complex<float> p = (k >= 0 && k < static_cast<int>(x.size())) ? x[k] * std::conj(ref[i]) : std::complex<float>{};
        pre[i + 1] = pre[i] + std::complex<double>(p);
    }
    const int half = 4 * f4::kSymbolSamples;   // amplitude averaged over ~8 symbols
    for (int i = 0; i < n; ++i) {
        const int a = std::max(0, i - half), b = std::min(n, i + half);
        const std::complex<double> env = (pre[b] - pre[a]) / double(b - a);
        const int k = bestOff + i;
        if (k >= 0 && k < static_cast<int>(x.size()))
            x[k] -= static_cast<float>(2.0 * std::real(std::complex<double>(ref[i]) * env));
    }
}

} // namespace

Ft4Decoder::Ft4Decoder(DecoderOptions opt) : opt_(opt), d_(std::make_unique<Impl>()) {}
Ft4Decoder::~Ft4Decoder() = default;

std::vector<Decode> Ft4Decoder::decode(const float* samples, int count, CallsignHashTable* hashes)
{
    std::vector<float> x(kNfft1, 0.0f);
    std::copy(samples, samples + std::min(count, kNfft1), x.begin());

    std::vector<Decode> results;
    std::unordered_set<std::string> seen;
    std::mutex resultMutex;

    const int nThreads = opt_.threads > 0 ? opt_.threads : std::max(1u, std::thread::hardware_concurrency());
    const std::vector<ApHyp> apHyps = buildApHypotheses(opt_);
    static const bool apDebug = std::getenv("FT8NEXT_AP_DEBUG") != nullptr;

    for (int pass = 1; pass <= opt_.passes; ++pass) {
        std::copy(x.begin(), x.end(), d_->fullIn);
        fftwf_execute(d_->planFull);

        const auto cands = d_->findCandidates(x, opt_);
        struct Found {
            Decode dec;
            f4::Tones tones;
            double f0;
            double t0;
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
                search(-6.0, 6.0, 1.0, tc - 12, tc + 12);
                const double df1 = bestDf;
                const int t1 = bestT;
                search(df1 - 0.8, df1 + 0.8, 0.2, t1 - 2, t1 + 2);
                // The 16 sync symbols span only 0.77 s; refine on all 105
                // symbols (strongest tone of each) for a sharper estimate.
                {
                    const double df2 = bestDf;
                    const int t2 = bestT;
                    float bestA = -1;
                    for (double df = df2 - 1.0; df <= df2 + 1.0 + 1e-9; df += 0.25) {
                        Impl::shiftFreq(bb, df, sh);
                        for (int t = t2 - 3; t <= t2 + 3; ++t) {
                            float a = 0;
                            for (int s = 0; s < f4::kNumSymbols; ++s) {
                                float m = 0;
                                for (int k = 0; k < 4; ++k)
                                    m = std::max(m, std::norm(d_->symbolBin(sh, t + kBbSps * s, k)));
                                a += m;
                            }
                            if (a > bestA) {
                                bestA = a;
                                bestDf = df;
                                bestT = t;
                            }
                        }
                    }
                }
                Impl::shiftFreq(bb, bestDf, best);

                cf Z[f4::kNumSymbols][4];
                for (int s = 0; s < f4::kNumSymbols; ++s)
                    for (int k = 0; k < 4; ++k)
                        Z[s][k] = d_->symbolBin(best, bestT + kBbSps * s, k);

                int costasHits = 0;
                for (int g = 0; g < 4; ++g)
                    for (int i = 0; i < 4; ++i) {
                        const int s = f4::kSyncPos[g] + i;
                        int arg = 0;
                        for (int k = 1; k < 4; ++k)
                            if (std::norm(Z[s][k]) > std::norm(Z[s][arg]))
                                arg = k;
                        costasHits += arg == f4::kCostas[g][i];
                    }
                if (costasHits < kMinCostas)
                    continue;

                LdpcResult r;
                float metric[174];
                Llr llr;
                for (int nsym = 1; nsym <= kMaxNsym; ++nsym) {
                    d_->bitMetrics(Z, nsym, metric);
                    Impl::toLlr(metric, kLlrScale, llr);
                    r = ldpcDecode(llr, opt_.ldpcIterations);
                    if (r.ok)
                        break;
                }
                if (!r.ok && costasHits >= kOsdMinCostas) {
                    d_->bitMetrics(Z, 2, metric);
                    Impl::toLlr(metric, kLlrScale, llr);
                    float dist = 0;
                    r = osdDecode(llr, 16, &dist);
                    if (r.ok && dist > kOsdMaxDistance)
                        r.ok = false;
                }
                int apType = 0;
                if (!r.ok && costasHits >= kApMinCostas && !apHyps.empty()) {
                    d_->bitMetrics(Z, 2, metric);
                    Llr base;
                    Impl::toLlr(metric, kLlrScale, base);
                    for (const ApHyp& h : apHyps) {
                        LdpcResult ar;
                        if (h.known == kPayloadBits) {
                            Payload p{};
                            for (int i = 0; i < kPayloadBits; ++i)
                                p[i] = static_cast<uint8_t>(h.v[i]);
                            ar.bits = f4::encodeCodeword(p);
                            ar.ok = true;
                        } else {
                            // The channel carries the scrambled payload.
                            Llr a = base;
                            for (int i = 0; i < kPayloadBits; ++i)
                                if (h.v[i] >= 0)
                                    a[i] = (h.v[i] ^ f4::xorBit(i)) ? -kApLlr : kApLlr;
                            ar = ldpcDecode(a, opt_.ldpcIterations);
                            if (!ar.ok)
                                ar = osdDecode(a, 16, nullptr);
                            if (ar.ok)
                                for (int i = 0; i < kPayloadBits; ++i)
                                    if (h.v[i] >= 0 && ar.bits[i] != (h.v[i] ^ f4::xorBit(i)))
                                        ar.ok = false;
                        }
                        if (!ar.ok)
                            continue;
                        const float dist = apDistance(base, ar.bits);
                        if (apDebug)
                            std::fprintf(stderr, "FT4 AP%d dist %.1f costas %d f %.1f\n", h.type, dist, costasHits, fCoarse);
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

                Payload chan{};
                std::copy(r.bits.begin(), r.bits.begin() + kPayloadBits, chan.begin());
                const Payload payload = f4::scramble(chan);
                if (std::all_of(payload.begin(), payload.end(), [](uint8_t b) { return b == 0; }))
                    continue;
                const f4::Tones tones = f4::payloadToTones(payload);

                int symErrors = 0;
                double psig = 0, pnoise = 0;
                int nNoise = 0;
                for (int s = 0; s < f4::kNumSymbols; ++s) {
                    int arg = 0;
                    for (int k = 0; k < 4; ++k) {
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
                if (symErrors > 66)
                    continue;
                psig /= f4::kNumSymbols;
                pnoise = nNoise ? pnoise / nNoise : 1e-12;
                const double ratio = std::max(psig / std::max(pnoise, 1e-20) - 1.0, 1e-4);
                const float snr =
                    static_cast<float>(10.0 * std::log10(ratio) - 10.0 * std::log10(2500.0 / f4::kToneSpacing));

                const DecodedMessage msg = unpackMessage(payload, hashes);
                Found f;
                f.dec.text = msg.text;
                f.dec.type = msg.type;
                f.dec.snr = std::max(-30.0f, std::round(snr));
                f.f0 = std::lround(fCoarse / kDf1) * kDf1 + bestDf;
                f.t0 = double(bestT) / kBbRate;
                f.dec.freq = static_cast<float>(f.f0);
                f.dec.dt = static_cast<float>(f.t0 - f4::kTxStartOffset);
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

        std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.dec.snr > b.dec.snr; });
        int newCount = 0;
        for (auto& f : found) {
            if (!seen.insert(f.dec.text).second)
                continue;
            ++newCount;
            subtractFt4(x, f.tones, f.f0, f.t0);
            results.push_back(f.dec);
        }
        if (newCount == 0)
            break;
    }
    std::sort(results.begin(), results.end(), [](const Decode& a, const Decode& b) { return a.freq < b.freq; });
    return results;
}

} // namespace ft8
