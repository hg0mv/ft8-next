// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - soft-decision LDPC(174,91) decoder (log-domain belief propagation).
#pragma once
#include "protocol.hpp"
#include <array>

namespace ft8 {

using Llr = std::array<float, 174>;   // > 0 means bit 0 is more likely

struct LdpcResult {
    bool ok = false;          // all parity checks satisfied and CRC matches
    int iterations = 0;
    int parityErrors = 0;     // unsatisfied checks of final hard decision
    Codeword bits{};
};

// Decode with sum-product BP; maxIterations ~ 30 is plenty for FT8.
// 'posteriorSum' receives the bit beliefs summed over the iterations: a better
// ordered-statistics input than the received LLRs alone.
LdpcResult ldpcDecode(const Llr& llr, int maxIterations = 30, Llr* posteriorSum = nullptr);

// Ordered-statistics decoding (order 1 + partial order 2) on the most
// reliable basis. Returns the closest codeword found; ok is true only if its
// CRC matches. 'distance' receives the soft distance (sum of |llr| over
// positions that disagree with the hard decision).
LdpcResult osdDecode(const Llr& llr, int order2Depth = 16, float* distance = nullptr);

// Number of unsatisfied parity checks for a hard-decision codeword.
int parityErrors(const Codeword& cw);

// True if the 91 systematic bits carry a valid CRC.
bool crcMatches(const Codeword& cw);

} // namespace ft8
