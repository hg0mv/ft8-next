// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/bandwatch.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <set>

namespace ft8 {

namespace {

std::string decodeEntities(const std::string& s)
{
    if (s.find('&') == std::string::npos)
        return s;
    static const std::pair<const char*, char> ents[] = {
        {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
    std::string out;
    for (size_t i = 0; i < s.size();) {
        bool hit = false;
        if (s[i] == '&')
            for (const auto& [e, c] : ents) {
                const size_t n = std::char_traits<char>::length(e);
                if (s.compare(i, n, e) == 0) {
                    out += c;
                    i += n;
                    hit = true;
                    break;
                }
            }
        if (!hit)
            out += s[i++];
    }
    return out;
}

// Attributes of one element, from just after its name up to '>' (exclusive).
// Values may be quoted with " or ', or (as in the service's own sample) bare.
std::map<std::string, std::string> attributes(const std::string& xml, size_t from, size_t to)
{
    std::map<std::string, std::string> a;
    size_t i = from;
    auto space = [&] {
        while (i < to && std::isspace(static_cast<unsigned char>(xml[i])))
            ++i;
    };
    while (i < to) {
        space();
        const size_t n0 = i;
        while (i < to && xml[i] != '=' && xml[i] != '/' && !std::isspace(static_cast<unsigned char>(xml[i])))
            ++i;
        const std::string name = xml.substr(n0, i - n0);
        space();
        if (i >= to || xml[i] != '=') {
            if (name.empty())
                ++i;   // a stray '/' or similar
            continue;
        }
        ++i;
        space();
        std::string value;
        if (i < to && (xml[i] == '"' || xml[i] == '\'')) {
            const char q = xml[i++];
            const size_t v0 = i;
            while (i < to && xml[i] != q)
                ++i;
            value = xml.substr(v0, i - v0);
            if (i < to)
                ++i;
        } else {
            const size_t v0 = i;
            while (i < to && !std::isspace(static_cast<unsigned char>(xml[i])) && xml[i] != '/')
                ++i;
            value = xml.substr(v0, i - v0);
        }
        if (!name.empty())
            a[name] = decodeEntities(value);
    }
    return a;
}

std::string get(const std::map<std::string, std::string>& a, const char* key)
{
    const auto it = a.find(key);
    return it == a.end() ? std::string() : it->second;
}

int64_t toInt(const std::string& s, int64_t fallback = 0)
{
    if (s.empty())
        return fallback;
    char* end = nullptr;
    const long long v = std::strtoll(s.c_str(), &end, 10);
    return end == s.c_str() ? fallback : v;
}

std::string upper(std::string s)
{
    for (auto& c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Each element <name ...> or <name .../> in the document.
template <typename F> void forEachElement(const std::string& xml, const std::string& name, F f)
{
    const std::string open = "<" + name;
    for (size_t p = xml.find(open); p != std::string::npos; p = xml.find(open, p + 1)) {
        const size_t a = p + open.size();
        if (a < xml.size() && !std::isspace(static_cast<unsigned char>(xml[a])) && xml[a] != '/' && xml[a] != '>')
            continue;   // a longer element name with the same start
        const size_t end = xml.find('>', a);
        if (end == std::string::npos)
            return;
        f(attributes(xml, a, end));
        p = end;
    }
}

} // namespace

PskQueryResult parsePskQuery(const std::string& xml)
{
    PskQueryResult r;
    if (xml.find("<receptionReports") == std::string::npos) {
        // Errors and rate-limit notices come back as plain text or HTML.
        std::string head = xml.substr(0, 200);
        std::replace(head.begin(), head.end(), '\n', ' ');
        r.error = head;
        return r;
    }
    r.ok = true;
    forEachElement(xml, "lastSequenceNumber",
                   [&](const auto& a) { r.lastSequenceNumber = static_cast<uint64_t>(toInt(get(a, "value"))); });
    forEachElement(xml, "receptionReport", [&](const auto& a) {
        ReceptionReport rep;
        rep.receiverCall = upper(get(a, "receiverCallsign"));
        rep.receiverLocator = get(a, "receiverLocator");
        rep.senderCall = upper(get(a, "senderCallsign"));
        rep.senderLocator = get(a, "senderLocator");
        rep.mode = get(a, "mode");
        rep.frequencyHz = static_cast<uint64_t>(std::max<int64_t>(0, toInt(get(a, "frequency"))));
        rep.timeUtc = toInt(get(a, "flowStartSeconds"));
        const std::string snr = get(a, "sNR");
        if (!snr.empty())
            rep.snr = static_cast<int>(toInt(snr));
        if (!rep.receiverCall.empty() || !rep.senderCall.empty())
            r.reports.push_back(std::move(rep));
    });
    return r;
}

const std::vector<BandEdges>& amateurBands()
{
    // Wide enough for every ITU region's allocation.
    static const std::vector<BandEdges> bands = {
        {"160 m", 1800000, 2000000},    {"80 m", 3500000, 4000000},     {"60 m", 5250000, 5450000},
        {"40 m", 7000000, 7300000},     {"30 m", 10100000, 10150000},   {"20 m", 14000000, 14350000},
        {"17 m", 18068000, 18168000},   {"15 m", 21000000, 21450000},   {"12 m", 24890000, 24990000},
        {"10 m", 28000000, 29700000},   {"6 m", 50000000, 54000000},    {"2 m", 144000000, 148000000},
    };
    return bands;
}

int bandIndexOf(uint64_t hz)
{
    const auto& b = amateurBands();
    for (size_t i = 0; i < b.size(); ++i)
        if (hz >= b[i].lo && hz <= b[i].hi)
            return static_cast<int>(i);
    return -1;
}

Opening rateOpening(int stations, double maxKm)
{
    if (stations <= 0)
        return Opening::None;
    if ((stations >= 10 && maxKm >= 1500) || (stations >= 3 && maxKm >= 5000))
        return Opening::Good;
    if ((stations >= 3 && maxKm >= 500) || stations >= 8)
        return Opening::Open;
    return Opening::Weak;
}

std::vector<BandActivity> summarizeBands(const std::vector<ReceptionReport>& reports, Side side,
                                         const std::string& home, const std::string& self, int64_t nowUtc,
                                         int64_t windowSec)
{
    const auto& bands = amateurBands();
    std::vector<BandActivity> out(bands.size());
    for (size_t i = 0; i < bands.size(); ++i)
        out[i].band = bands[i].name;
    const auto me = gridToLatLon(home);
    const std::string selfU = upper(self);

    std::vector<std::map<std::string, double>> far(bands.size());   // call -> km (-1 unknown)
    for (const auto& r : reports) {
        if (r.timeUtc < nowUtc - windowSec)
            continue;
        const int b = bandIndexOf(r.frequencyHz);
        if (b < 0)
            continue;
        const std::string& call = side == Side::HeardMe ? r.receiverCall : r.senderCall;
        const std::string& loc = side == Side::HeardMe ? r.receiverLocator : r.senderLocator;
        if (call.empty() || call == selfU)
            continue;
        auto& a = out[static_cast<size_t>(b)];
        ++a.reports;
        a.latest = std::max(a.latest, r.timeUtc);
        if (r.snr && (!a.bestSnr || *r.snr > *a.bestSnr))
            a.bestSnr = r.snr;
        double km = -1;
        if (me && loc.size() >= 4)
            if (const auto p = gridToLatLon(loc.substr(0, std::min<size_t>(loc.size(), 6))))
                km = distanceKm(*me, *p);
        auto [it, fresh] = far[static_cast<size_t>(b)].emplace(call, km);
        if (!fresh && km > it->second)
            it->second = km;
    }
    for (size_t i = 0; i < bands.size(); ++i) {
        auto& a = out[i];
        a.stations = static_cast<int>(far[i].size());
        std::vector<std::pair<std::string, double>> list(far[i].begin(), far[i].end());
        std::sort(list.begin(), list.end(), [](const auto& x, const auto& y) {
            return x.second != y.second ? x.second > y.second : x.first < y.first;
        });
        if (!list.empty() && list.front().second > 0) {
            a.maxKm = list.front().second;
            a.farthestCall = list.front().first;
        }
        if (list.size() > 5)
            list.resize(5);
        a.farthest = std::move(list);
        a.opening = rateOpening(a.stations, a.maxKm);
    }
    return out;
}

} // namespace ft8
