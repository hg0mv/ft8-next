// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - choosing a clear transmit frequency.
#pragma once

#include <optional>
#include <vector>

namespace ft8 {

// An FT8 signal occupies [f0, f0 + kSignalWidthHz) (8 tones of 6.25 Hz).
constexpr int kSignalWidthHz = 50;
// An FT4 signal: 4 tones of 20.8 Hz.
constexpr int kFt4SignalWidthHz = 84;

// Clear audio frequency (tone 0) closest to 'current' within [lo, hi], given
// the tone-0 frequencies of stations heard in the slots we transmit in.
// 'guard' Hz is kept free on both sides of our signal. Returns nullopt if
// the band has no gap wide enough.
std::optional<int> findClearFrequency(const std::vector<int>& occupied, int current, int lo, int hi,
                                      int guard = 10, int width = kSignalWidthHz);

// True if a station at tone-0 frequency 'other' overlaps our signal at 'tx'
// (with the same guard).
bool overlaps(int tx, int other, int guard = 10, int width = kSignalWidthHz);

} // namespace ft8
