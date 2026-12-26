// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - a priori (AP) decoding helpers shared by the FT8 and FT4 decoders.
#include "ap.hpp"
#include "decimal.hpp"

#include <cmath>
#include <cstdlib>

namespace ft8::detail {

// Acceptance limit on the soft distance between the decoded codeword and the
// unconstrained soft bits (see apDistance). Calibrated with the bench and
// noise commands of ft8next-cli: no false decodes in noise, most of the gain
// kept. Fully known messages have no CRC protection left, so they get a
// tighter limit.
float apMaxDistance(int type)
{
    static const float overrideAll = [] {
        const char* e = std::getenv("FT8NEXT_AP_MAXDIST");
        return e ? static_cast<float>(parseDecimal(e)) : -1.0f;
    }();
    if (overrideAll > 0)
        return overrideAll;
    // Partly known messages are still checked by the CRC; noise never passed it
    // in testing. True decodes: median ~45, 90 % below ~80.
    // Fully known messages: noise gives 278 +/- 30, true decodes median ~80,
    // 90 % below ~140.
    return type >= ApMyDxRrr ? 140.0f : 100.0f;
}

std::vector<ApHyp> buildApHypotheses(const DecoderOptions& o)
{
    std::vector<ApHyp> out;
    if (!o.apEnabled)
        return out;
    // Pack a template message and keep the given bit ranges (always i3 = 1).
    auto add = [&](int type, const std::string& text, std::initializer_list<std::pair<int, int>> ranges) {
        const auto p = packMessage(text);
        if (!p)
            return;
        if ((*p)[74] != 0 || (*p)[75] != 0 || (*p)[76] != 1)   // must be a standard (i3 = 1) message
            return;
        ApHyp h;
        h.type = type;
        h.v.fill(-1);
        for (auto [a, b] : ranges)
            for (int i = a; i <= b; ++i) {
                h.v[i] = static_cast<int8_t>((*p)[i]);
                ++h.known;
            }
        out.push_back(h);
    };
    const std::string my = o.apMyCall, dx = o.apDxCall;
    if (o.apCq)
        add(ApCq, "CQ K1ABC FN42", {{0, 28}, {74, 76}});
    if (!my.empty() && isStandardCallsign(my)) {
        add(ApMyCall, my + " K1ABC FN42", {{0, 28}, {74, 76}});
        if (!dx.empty() && isStandardCallsign(dx) && dx != my) {
            add(ApMyDx, my + " " + dx + " FN42", {{0, 57}, {74, 76}});
            add(ApMyDxRrr, my + " " + dx + " RRR", {{0, 76}});
            add(ApMyDx73, my + " " + dx + " 73", {{0, 76}});
            add(ApMyDxRr73, my + " " + dx + " RR73", {{0, 76}});
        }
    }
    return out;
}

// Soft distance of a codeword from the received soft bits: the sum of |llr|
// over bits where they disagree. Pure noise gives ~ 87 disagreements.
float apDistance(const Llr& llr, const Codeword& cw)
{
    float d = 0;
    for (int i = 0; i < 174; ++i)
        if ((llr[i] < 0) != (cw[i] != 0))
            d += std::abs(llr[i]);
    return d;
}

} // namespace ft8::detail
