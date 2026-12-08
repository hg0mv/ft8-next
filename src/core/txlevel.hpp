// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - automatic TX audio level search.
//
// While a steady carrier is transmitted, the audio drive is raised step by
// step and the radio's ALC and output power meters are read back. The best
// drive is just below the point where the ALC starts to act or the output
// power stops growing: there the transmitter is linear (clean signal, no
// splatter) and still gives practically full power.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace ft8 {

struct TxMeterSample {
    double gainDb = 0;          // digital TX level used for this step
    std::optional<double> alc;  // 0..1 (Hamlib scale), if the rig reports it
    std::optional<double> power;// relative 0..1 or watts: only ratios are used
    std::optional<double> swr;
};

class TxLevelSearch {
public:
    enum class State { Running, Done, Failed };
    enum class Reason {
        None,
        AlcKnee,         // ALC started to act: result is just below it
        PowerPlateau,    // output stopped growing: result is at the knee
        MaxDrive,        // even full digital level is not enough
        NoOutput,        // no measurable RF output at all
        HighSwr,         // antenna problem, stopped for safety
        NoMeters,        // the rig reports neither ALC nor power
        TooHotAtMin,     // ALC acts even at the lowest level
    };

    struct Params {
        double startDb = -30.0;
        double stepDb = 1.0;
        double maxDb = 0.0;
        double minDb = -60.0;
        double alcThreshold = 0.10;   // ALC reading that counts as "acting"
        double backoffDb = 1.0;       // stay this far below the ALC knee
        double plateauRatio = 0.03;   // < 3 % power growth per step = flat
        double swrLimit = 3.0;
    };

    TxLevelSearch() : TxLevelSearch(Params{}) {}
    explicit TxLevelSearch(const Params& p);

    // Drive level to transmit now.
    double currentGainDb() const { return gain_; }
    State state() const { return state_; }
    Reason reason() const { return reason_; }
    double resultDb() const { return result_; }
    const std::vector<TxMeterSample>& samples() const { return samples_; }

    // Feed the meters measured at currentGainDb(); advances the search.
    State feed(const TxMeterSample& s);

    static std::string reasonText(Reason r);

private:
    void finish(State st, Reason r, double result);

    Params p_;
    double gain_;
    bool goingDown_ = false;
    State state_ = State::Running;
    Reason reason_ = Reason::None;
    double result_ = 0;
    std::vector<TxMeterSample> samples_;
};

} // namespace ft8
