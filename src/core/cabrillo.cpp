// SPDX-License-Identifier: GPL-3.0-or-later
#include "cabrillo.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>

namespace ft8 {
namespace {

// Days since a fixed epoch (proleptic Gregorian), to measure breaks.
long dayNumber(const std::string& yyyymmdd)
{
    if (yyyymmdd.size() < 8)
        return 0;
    long y = std::atol(yyyymmdd.substr(0, 4).c_str());
    const long m = std::atol(yyyymmdd.substr(4, 2).c_str()), d = std::atol(yyyymmdd.substr(6, 2).c_str());
    y -= m <= 2;
    const long era = y / 400, yoe = y - era * 400;
    const long doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy;
}

std::string upper(std::string s)
{
    for (auto& c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string lower(std::string s)
{
    for (auto& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string padded(const std::string& s, size_t width)
{
    return s.size() < width ? s + std::string(width - s.size(), ' ') : s;
}

// kHz below 30 MHz, the band's designator above, as Cabrillo wants it.
std::string frequency(const AdifQso& q)
{
    static const std::map<std::string, std::pair<const char*, const char*>> bands = {
        {"160m", {"1800", "1800"}}, {"80m", {"3500", "3500"}},    {"60m", {"5357", "5357"}},
        {"40m", {"7000", "7000"}},  {"30m", {"10100", "10100"}},  {"20m", {"14000", "14000"}},
        {"17m", {"18068", "18068"}}, {"15m", {"21000", "21000"}}, {"12m", {"24890", "24890"}},
        {"10m", {"28000", "28000"}}, {"6m", {"50", ""}},          {"4m", {"70", ""}},
        {"2m", {"144", ""}},        {"1.25m", {"222", ""}},       {"70cm", {"432", ""}},
        {"23cm", {"1.2G", ""}}};
    const auto it = bands.find(lower(q.get("BAND")));
    if (it != bands.end() && !*it->second.second)
        return it->second.first;
    // ADIF always has a decimal point; atof would follow the user's locale.
    std::istringstream in(q.get("FREQ"));
    in.imbue(std::locale::classic());
    double mhz = 0;
    in >> mhz;
    if (mhz > 0)
        return std::to_string(static_cast<long>(mhz * 1000.0 + 1e-6));
    return it != bands.end() ? it->second.first : "";
}

std::string serialText(const AdifQso& q, const char* number, const char* text)
{
    if (const std::string s = q.get(text); !s.empty())
        return s;
    const std::string n = q.get(number);
    if (n.empty())
        return {};
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04d", std::atoi(n.c_str()));
    return buf;
}

// What was sent ("sent" true) or received, as the contest writes it; empty if incomplete.
std::string exchange(const AdifQso& q, bool sent)
{
    const std::string id = q.get("CONTEST_ID");
    const std::string grid = upper(q.get(sent ? "MY_GRIDSQUARE" : "GRIDSQUARE"));
    if (id == "ARRL-FIELD-DAY")
        return q.get(sent ? "STX_STRING" : "SRX_STRING");
    const std::string rst = q.get(sent ? "RST_SENT" : "RST_RCVD");
    const std::string serial = sent ? serialText(q, "STX", "STX_STRING") : serialText(q, "SRX", "SRX_STRING");
    if (id == "FT-ROUNDUP")
        return rst.empty() || serial.empty() ? std::string() : rst + " " + serial;
    if (id == "EU-VHF")   // "590003 JN97AB"
        return rst.empty() || serial.empty() || grid.size() < 6 ? std::string() : rst + serial + " " + grid.substr(0, 6);
    return grid.size() < 4 ? std::string() : grid.substr(0, 4);
}

} // namespace

std::vector<ContestEvent> contestEvents(const AdifLog& log)
{
    std::map<std::string, std::vector<std::pair<std::string, size_t>>> byId;
    for (size_t i = 0; i < log.qsos.size(); ++i)
        if (const std::string id = log.qsos[i].get("CONTEST_ID"); !id.empty())
            byId[id].emplace_back(log.qsos[i].startKey(), i);
    std::vector<ContestEvent> out;
    for (auto& [id, list] : byId) {
        std::sort(list.begin(), list.end());
        ContestEvent e;
        for (const auto& [start, index] : list) {
            const std::string date = start.substr(0, 8);
            if (!e.qsos.empty() && dayNumber(date) - dayNumber(e.lastDate) > kContestGapDays) {
                out.push_back(e);
                e = {};
            }
            if (e.qsos.empty()) {
                e.id = id;
                e.firstDate = date;
            }
            e.lastDate = date;
            e.qsos.push_back(index);
        }
        out.push_back(e);
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const ContestEvent& a, const ContestEvent& b) { return a.firstDate < b.firstDate; });
    return out;
}

std::string cabrilloContestName(const std::string& adifId)
{
    if (adifId == "FT-ROUNDUP")
        return "FT8-RU";
    if (adifId == "ARRL-FIELD-DAY")
        return "ARRL-FD";
    return adifId;
}

std::string cabrilloQsoLine(const AdifQso& q, const std::string& myCall)
{
    const std::string call = upper(q.get("CALL")), date = q.get("QSO_DATE"), time = q.get("TIME_ON");
    const std::string sent = exchange(q, true), rcvd = exchange(q, false), freq = frequency(q);
    if (call.empty() || date.size() != 8 || time.size() < 4 || sent.empty() || rcvd.empty() || freq.empty())
        return {};
    std::string mine = upper(q.get("STATION_CALLSIGN"));
    if (mine.empty())
        mine = upper(myCall);
    const std::string day = date.substr(0, 4) + "-" + date.substr(4, 2) + "-" + date.substr(6, 2);
    return "QSO: " + std::string(freq.size() < 5 ? 5 - freq.size() : 0, ' ') + freq + " DG " + day + " " +
           time.substr(0, 4) + " " + padded(mine, 13) + " " + padded(sent, 13) + " " + padded(call, 13) + " " + rcvd;
}

std::string writeCabrillo(const CabrilloHeader& h, const AdifLog& log, const ContestEvent& event, int* skipped)
{
    std::string out = "START-OF-LOG: 3.0\n";
    auto line = [&](const char* name, const std::string& value) {
        if (!value.empty())
            out += std::string(name) + ": " + value + "\n";
    };
    line("CONTEST", h.contest);
    line("CALLSIGN", upper(h.call));
    line("LOCATION", h.location);
    line("GRID-LOCATOR", upper(h.gridLocator));
    line("CATEGORY-OPERATOR", h.categoryOperator);
    line("CATEGORY-POWER", h.categoryPower);
    line("CATEGORY-ASSISTED", h.categoryAssisted);
    line("NAME", h.name);
    line("CLUB", h.club);
    line("CREATED-BY", "FT-8 Next");
    int left = 0;
    for (const size_t i : event.qsos) {
        const std::string qso = cabrilloQsoLine(log.qsos[i], h.call);
        if (qso.empty())
            ++left;
        else
            out += qso + "\n";
    }
    if (skipped)
        *skipped = left;
    return out + "END-OF-LOG:\n";
}

std::string dupeKey(const std::string& call, const std::string& band) { return upper(call) + "|" + lower(band); }

std::set<std::string> contestWorked(const AdifLog& log, const std::string& contestId, const std::string& today)
{
    std::set<std::string> out;
    if (contestId.empty())
        return out;
    const long from = dayNumber(today) - kContestGapDays;
    for (const auto& q : log.qsos)
        if (q.get("CONTEST_ID") == contestId && dayNumber(q.get("QSO_DATE")) >= from)
            out.insert(dupeKey(q.get("CALL"), q.get("BAND")));
    return out;
}

} // namespace ft8
