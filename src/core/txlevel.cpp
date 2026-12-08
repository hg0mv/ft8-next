// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/txlevel.hpp"

#include <algorithm>

namespace ft8 {

TxLevelSearch::TxLevelSearch(const Params& p) : p_(p), gain_(p.startDb) {}

void TxLevelSearch::finish(State st, Reason r, double result)
{
    state_ = st;
    reason_ = r;
    result_ = std::clamp(result, p_.minDb, p_.maxDb);
    gain_ = result_;
}

TxLevelSearch::State TxLevelSearch::feed(const TxMeterSample& in)
{
    if (state_ != State::Running)
        return state_;
    TxMeterSample s = in;
    s.gainDb = gain_;
    samples_.push_back(s);

    if (s.swr && *s.swr > p_.swrLimit) {
        finish(State::Failed, Reason::HighSwr, p_.minDb);
        return state_;
    }
    if (!s.alc && !s.power) {
        finish(State::Failed, Reason::NoMeters, gain_);
        return state_;
    }

    const bool alcActs = s.alc && *s.alc >= p_.alcThreshold;

    // Started too hot: walk down until the ALC is quiet again.
    if (samples_.size() == 1 && alcActs)
        goingDown_ = true;
    if (goingDown_) {
        if (!alcActs) {
            finish(State::Done, Reason::AlcKnee, gain_ - p_.backoffDb);
        } else if (gain_ - 3.0 < p_.minDb) {
            finish(State::Failed, Reason::TooHotAtMin, p_.minDb);
        } else {
            gain_ -= 3.0;
        }
        return state_;
    }

    if (alcActs) {
        finish(State::Done, Reason::AlcKnee, gain_ - p_.stepDb - p_.backoffDb);
        return state_;
    }

    // Power plateau: compare with the step before. Only meaningful once the
    // output is clearly above the meter's noise.
    if (s.power && samples_.size() >= 3) {
        double peak = 0, floor = 1e300;
        for (const auto& x : samples_)
            if (x.power) {
                peak = std::max(peak, *x.power);
                floor = std::min(floor, *x.power);
            }
        // The output must have risen well above where it started (meter offset),
        // otherwise a flat reading only means "not transmitting yet".
        const bool risen = peak > 4.0 * std::max(floor, 1e-9);
        const auto& prev = samples_[samples_.size() - 2];
        const auto& prev2 = samples_[samples_.size() - 3];
        if (risen && prev.power && prev2.power && *s.power > 0.33 * peak) {
            const double g1 = (*s.power - *prev.power) / std::max(*prev.power, 1e-9);
            const double g2 = (*prev.power - *prev2.power) / std::max(*prev2.power, 1e-9);
            if (g1 < p_.plateauRatio && g2 < p_.plateauRatio) {
                // Lowest level that already gave ~90 % of the plateau power.
                double best = gain_;
                for (const auto& x : samples_)
                    if (x.power && *x.power >= 0.9 * peak) {
                        best = x.gainDb;
                        break;
                    }
                finish(State::Done, Reason::PowerPlateau, best);
                return state_;
            }
        }
    }

    if (gain_ + p_.stepDb > p_.maxDb + 1e-9) {
        double peak = 0;
        for (const auto& x : samples_)
            if (x.power)
                peak = std::max(peak, *x.power);
        if (s.power && peak < 0.02)
            finish(State::Failed, Reason::NoOutput, p_.maxDb);
        else
            finish(State::Done, Reason::MaxDrive, p_.maxDb);
        return state_;
    }
    gain_ += p_.stepDb;
    return state_;
}

std::string TxLevelSearch::reasonText(Reason r)
{
    switch (r) {
    case Reason::None: return "";
    case Reason::AlcKnee: return "alc-knee";
    case Reason::PowerPlateau: return "power-plateau";
    case Reason::MaxDrive: return "max-drive";
    case Reason::NoOutput: return "no-output";
    case Reason::HighSwr: return "high-swr";
    case Reason::NoMeters: return "no-meters";
    case Reason::TooHotAtMin: return "too-hot";
    }
    return "";
}

} // namespace ft8
