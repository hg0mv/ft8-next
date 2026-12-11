// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/timesync.hpp"

#include <algorithm>
#include <cmath>

namespace ft8 {

namespace {

// Seconds between the NTP era 0 epoch (1900) and the Unix epoch (1970).
constexpr int64_t kNtpUnixDelta = 2208988800LL;

void putTimestamp(uint8_t* p, UnixUs t)
{
    const int64_t sec = t / 1000000 + kNtpUnixDelta;
    const int64_t us = t % 1000000;
    const uint32_t s32 = static_cast<uint32_t>(sec);
    const uint32_t f32 = static_cast<uint32_t>((static_cast<uint64_t>(us) << 32) / 1000000);
    for (int i = 0; i < 4; ++i) {
        p[i] = static_cast<uint8_t>(s32 >> (24 - 8 * i));
        p[4 + i] = static_cast<uint8_t>(f32 >> (24 - 8 * i));
    }
}

uint64_t rawTimestamp(const uint8_t* p)
{
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i)
        v = (v << 8) | p[i];
    return v;
}

// NTP timestamp -> Unix microseconds. The 32-bit seconds field wraps in 2036
// (era 1): pick the era that lands closest to the reference time.
UnixUs toUnixUs(uint64_t raw, UnixUs reference)
{
    const int64_t sec = static_cast<int64_t>(raw >> 32);
    const int64_t us = static_cast<int64_t>(((raw & 0xffffffffULL) * 1000000ULL) >> 32);
    int64_t best = 0;
    int64_t bestDiff = INT64_MAX;
    for (int64_t era = 0; era <= 1; ++era) {
        const int64_t t = (sec + era * (int64_t(1) << 32) - kNtpUnixDelta) * 1000000 + us;
        const int64_t d = std::llabs(t - reference);
        if (d < bestDiff) {
            bestDiff = d;
            best = t;
        }
    }
    return best;
}

double medianOf(std::vector<double> v)
{
    const size_t n = v.size();
    std::nth_element(v.begin(), v.begin() + n / 2, v.end());
    double m = v[n / 2];
    if (n % 2 == 0) {
        const double lo = *std::max_element(v.begin(), v.begin() + n / 2);
        m = (m + lo) / 2;
    }
    return m;
}

} // namespace

std::array<uint8_t, 48> sntpRequest(UnixUs sendTime)
{
    std::array<uint8_t, 48> p {};
    p[0] = (0 << 6) | (4 << 3) | 3;   // LI 0, version 4, mode 3 (client)
    putTimestamp(p.data() + 40, sendTime);
    return p;
}

SntpSample sntpParse(const uint8_t* d, size_t size, UnixUs t1, UnixUs t4)
{
    SntpSample s;
    if (size < 48) {
        s.error = "short packet";
        return s;
    }
    const int li = d[0] >> 6;
    const int mode = d[0] & 7;
    s.stratum = d[1];
    if (mode != 4 && mode != 5) {
        s.error = "not a server reply";
        return s;
    }
    if (li == 3 || s.stratum == 0 || s.stratum > 15) {
        s.error = "server not synchronised";
        return s;
    }
    // The originate timestamp must be the transmit timestamp we sent.
    std::array<uint8_t, 8> sent {};
    putTimestamp(sent.data(), t1);
    if (!std::equal(sent.begin(), sent.end(), d + 24)) {
        s.error = "reply does not match the request";
        return s;
    }
    const uint64_t r2 = rawTimestamp(d + 32), r3 = rawTimestamp(d + 40);
    if (r3 == 0) {
        s.error = "empty transmit timestamp";
        return s;
    }
    const UnixUs t2 = toUnixUs(r2, t1), t3 = toUnixUs(r3, t4);
    s.offsetMs = ((double(t2 - t1) + double(t3 - t4)) / 2.0) / 1000.0;
    s.delayMs = (double(t4 - t1) - double(t3 - t2)) / 1000.0;
    if (s.delayMs < 0)
        s.delayMs = 0;   // clock granularity
    s.ok = true;
    return s;
}

std::optional<SntpSample> bestSntpSample(const std::vector<SntpSample>& samples)
{
    std::optional<SntpSample> best;
    for (const auto& s : samples)
        if (s.ok && (!best || s.delayMs < best->delayMs))
            best = s;
    return best;
}

DtStats dtStats(const std::vector<float>& dts)
{
    DtStats r;
    std::vector<double> v;
    v.reserve(dts.size());
    for (float x : dts)
        if (std::isfinite(x))
            v.push_back(x);
    r.count = static_cast<int>(v.size());
    if (v.empty())
        return r;
    double sum = 0;
    for (double x : v)
        sum += x;
    r.mean = sum / v.size();
    r.median = medianOf(v);
    std::vector<double> dev;
    dev.reserve(v.size());
    for (double x : v)
        dev.push_back(std::fabs(x - r.median));
    r.spread = medianOf(dev);
    return r;
}

ClockVerdict assessClock(const ClockInputs& in, const ClockLimits& lim)
{
    ClockVerdict v;
    auto raise = [&](ClockLevel l, ClockVerdict::Reason why) {
        if (static_cast<int>(l) > static_cast<int>(v.level)) {
            v.level = l;
            v.reason = why;
        }
    };
    // A measured offset beats the daemon's word: an NTP offset of +x ms means
    // the local clock is x ms slow, hence the sign flip.
    std::optional<double> off = in.ntpOffsetMs ? in.ntpOffsetMs : in.daemonOffsetMs;
    if (off)
        v.clockErrorMs = -*off;

    if (off) {
        const double a = std::fabs(*off);
        raise(a <= lim.okMs ? ClockLevel::Ok : a <= lim.badMs ? ClockLevel::Warn : ClockLevel::Bad,
              a <= lim.okMs ? ClockVerdict::Reason::None : ClockVerdict::Reason::Offset);
    }
    if (in.daemonSynced) {
        // Not synchronised but measured close: it will drift, so only warn.
        if (!*in.daemonSynced)
            raise(off ? ClockLevel::Warn : ClockLevel::Bad, ClockVerdict::Reason::NotSynced);
        else
            raise(ClockLevel::Ok, ClockVerdict::Reason::None);
    }
    if (in.dt.count >= lim.dtMinCount) {
        const double a = std::fabs(in.dt.median);
        if (a > lim.dtBadS)
            raise(ClockLevel::Bad, ClockVerdict::Reason::Dt);
        else if (a > lim.dtWarnS)
            raise(ClockLevel::Warn, ClockVerdict::Reason::Dt);
        else
            raise(ClockLevel::Ok, ClockVerdict::Reason::None);
    }
    return v;
}

} // namespace ft8
