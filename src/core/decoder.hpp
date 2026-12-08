// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - FT8 decoder (original implementation).
//
// Pipeline:
//   1. Coarse search: quarter-symbol-step spectrogram, Costas-array score per
//      (time, frequency) cell, candidate list with non-maximum suppression.
//   2. Per candidate: FFT-based mix-down to a 200 Hz complex baseband
//      (32 samples per symbol), fine time / frequency sync on the Costas
//      arrays, coherent symbol spectra.
//   3. Soft bits from 1-, 2- and 3-symbol coherent tone metrics, LDPC
//      belief propagation, CRC check, message unpack.
//   4. Successful signals are re-synthesised and subtracted, and the search
//      repeats to dig out weaker signals hidden under strong ones.
#pragma once
#include "message.hpp"
#include "protocol.hpp"

#include <memory>
#include <string>
#include <vector>

namespace ft8 {

struct Decode {
    std::string text;
    MessageType type = MessageType::Unsupported;
    float snr = 0;        // dB in 2500 Hz reference bandwidth
    float dt = 0;         // seconds, relative to the nominal 0.5 s start
    float freq = 0;       // Hz, tone 0
    float syncScore = 0;
    int pass = 0;         // subtraction pass that found it (1-based)
    int apType = 0;       // 0 = plain decode; >0 = a priori hypothesis used (see ApType)
    Payload payload{};
};

// A priori (AP) decoding: when a signal is too weak to decode on its own,
// assume parts of the message that are already known from the station's own
// context and decode only the rest. Mirrors how an operator "expects" an answer.
enum ApType {
    ApNone = 0,
    ApCq = 1,          // CQ ??? ???
    ApMyCall = 2,      // MYCALL ??? ???
    ApMyDx = 3,        // MYCALL DXCALL ???
    ApMyDxRrr = 4,     // MYCALL DXCALL RRR
    ApMyDx73 = 5,      // MYCALL DXCALL 73
    ApMyDxRr73 = 6,    // MYCALL DXCALL RR73
};

struct DecoderOptions {
    float minFreq = 100.0f;
    float maxFreq = 3000.0f;
    int maxCandidates = 300;
    float minSync = 1.6f;      // normalised coarse sync threshold
    int passes = 3;            // subtraction passes
    int ldpcIterations = 30;
    int threads = 0;           // 0 = hardware concurrency
    // AP decoding context. Empty myCall disables the call-based hypotheses;
    // empty dxCall disables the QSO-partner ones.
    bool apEnabled = true;
    bool apCq = true;
    std::string apMyCall;
    std::string apDxCall;
};

class Decoder {
public:
    explicit Decoder(DecoderOptions opt = {});
    ~Decoder();
    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;

    // samples: mono float audio at 12 kHz, sample 0 = start of the 15 s slot.
    // Up to 15 s are used; shorter input is zero padded.
    std::vector<Decode> decode(const float* samples, int count, CallsignHashTable* hashes = nullptr);

    const DecoderOptions& options() const { return opt_; }
    void setOptions(const DecoderOptions& o) { opt_ = o; }

private:
    void subtract(std::vector<float>& x, const Tones& tones, double f0, double t0);
    struct Impl;
    DecoderOptions opt_;
    std::unique_ptr<Impl> d_;
};

} // namespace ft8
