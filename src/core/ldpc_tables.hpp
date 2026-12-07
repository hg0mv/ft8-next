// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace ft8 {
constexpr int kLdpcN = 174; // codeword bits
constexpr int kLdpcK = 91;  // 77 payload + 14 CRC
constexpr int kLdpcM = 83;  // parity checks
extern const uint8_t kLdpcGenerator[kLdpcM][12];
extern const uint8_t kLdpcChecks[kLdpcM][7];
} // namespace ft8
