// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/freqplan.hpp"

#include <algorithm>
#include <cstdlib>

namespace ft8 {

bool overlaps(int tx, int other, int guard, int width)
{
    // Two signals [a, a+W) and [b, b+W) plus guard collide when |a-b| < W + guard.
    return std::abs(tx - other) < width + guard;
}

std::optional<int> findClearFrequency(const std::vector<int>& occupied, int current, int lo, int hi, int guard, int width)
{
    hi -= width;   // tone 0 must leave room for the whole signal
    if (hi < lo)
        return std::nullopt;
    auto clear = [&](int f) {
        return std::none_of(occupied.begin(), occupied.end(), [&](int o) { return overlaps(f, o, guard, width); });
    };
    // Walk outwards from the current frequency in 5 Hz steps; the first clear
    // spot is the nearest one. Prefer staying put if already clear.
    const int start = std::clamp(current, lo, hi);
    for (int d = 0; d <= hi - lo; d += 5) {
        for (int f : {start - d, start + d})
            if (f >= lo && f <= hi && clear(f)) {
                // Centre the signal in its gap when the gap is narrow, so a
                // slightly drifting neighbour does not land on us at once.
                int a = f, b = f;
                while (a - 5 >= lo && clear(a - 5) && f - a < 100)
                    a -= 5;
                while (b + 5 <= hi && clear(b + 5) && b - f < 100)
                    b += 5;
                if (d == 0)
                    return f;
                return (b - a) < 100 ? (a + b) / 2 : f;
            }
    }
    return std::nullopt;
}

} // namespace ft8
