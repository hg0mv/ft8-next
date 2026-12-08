// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - a priori (AP) decoding helpers (internal to the decoders).
#pragma once
#include "decoder.hpp"
#include "ldpc.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace ft8::detail {

constexpr float kLlrScale = 4.0f;           // soft-bit scaling, tuned on AWGN
constexpr float kApLlr = 4.0f * kLlrScale;  // confidence given to the assumed bits

// One AP hypothesis: payload bits that are assumed (-1 = unknown).
struct ApHyp {
    int type = 0;
    std::array<int8_t, kPayloadBits> v{};
    int known = 0;
};

// Acceptance limit on the soft distance of an AP result (see apDistance).
float apMaxDistance(int type);

// Hypotheses for the current station context (empty when AP is off).
std::vector<ApHyp> buildApHypotheses(const DecoderOptions& o);

// Soft distance of a codeword from the received soft bits: the sum of |llr|
// over bits where they disagree.
float apDistance(const Llr& llr, const Codeword& cw);

} // namespace ft8::detail
