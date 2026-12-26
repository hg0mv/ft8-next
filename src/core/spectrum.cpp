// SPDX-License-Identifier: GPL-3.0-or-later
#include "spectrum.hpp"

#include <algorithm>

namespace ft8 {

std::string webSpectrum(const std::vector<float>& db, double binHz, float& floor)
{
    if (db.empty())
        return std::string(kWebBins, '\0');
    std::vector<float> peak(kWebBins);
    const int last = static_cast<int>(db.size()) - 1;
    for (int i = 0; i < kWebBins; ++i) {
        const int from = std::min(static_cast<int>((100 + 5 * i) / binHz), last);
        const int to = std::min(static_cast<int>((105 + 5 * i) / binHz), last);
        peak[i] = *std::max_element(db.begin() + from, db.begin() + to + 1);
    }
    // As the desktop waterfall: a low quantile of what is shown, averaged over time.
    std::vector<float> sorted(peak);
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 3, sorted.end());
    const float now = sorted[sorted.size() / 3];
    floor = floor == 0 ? now : 0.95f * floor + 0.05f * now;
    std::string out(kWebBins, '\0');
    for (int i = 0; i < kWebBins; ++i)
        out[i] = static_cast<char>(std::clamp((peak[i] - floor + 3.0f) * 255.0f / 40.0f, 0.0f, 255.0f));
    return out;
}

} // namespace ft8
