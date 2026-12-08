// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - FT4 decoder (original implementation).
//
// Same pipeline as the FT8 decoder (coarse Costas search, per-candidate
// baseband with fine sync, multi-symbol coherent soft bits, LDPC/OSD, AP,
// subtraction passes), with FT4's 4-tone 48 ms symbols in a 7.5 s period.
// Decodes use the shared Decode / DecoderOptions types; dt is relative to the
// nominal 0.5 s start.
#pragma once
#include "decoder.hpp"

#include <memory>
#include <vector>

namespace ft8 {

class Ft4Decoder {
public:
    explicit Ft4Decoder(DecoderOptions opt = {});
    ~Ft4Decoder();
    Ft4Decoder(const Ft4Decoder&) = delete;
    Ft4Decoder& operator=(const Ft4Decoder&) = delete;

    // samples: mono float audio at 12 kHz, sample 0 = start of the 7.5 s period.
    std::vector<Decode> decode(const float* samples, int count, CallsignHashTable* hashes = nullptr);

    const DecoderOptions& options() const { return opt_; }
    void setOptions(const DecoderOptions& o) { opt_ = o; }

private:
    struct Impl;
    DecoderOptions opt_;
    std::unique_ptr<Impl> d_;
};

} // namespace ft8
