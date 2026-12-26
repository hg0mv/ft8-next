// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - one line of the web page's waterfall.
#pragma once
#include <string>
#include <vector>

namespace ft8 {

constexpr int kWebBins = 600;   // 5 Hz each, from 100 Hz

// Power spectrum in dB (bins of binHz) to kWebBins bytes over 100-3100 Hz. 'floor'
// is the running noise level: start it at 0 and pass the same one every time.
std::string webSpectrum(const std::vector<float>& db, double binHz, float& floor);

} // namespace ft8
