// SPDX-License-Identifier: GPL-3.0-or-later
#include "worked.hpp"
#include "decimal.hpp"

#include <cctype>
#include <cstdlib>

namespace ft8 {
namespace {

std::string upper(std::string_view s)
{
    std::string r(s);
    for (char& c : r)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return r;
}

std::string lower(std::string_view s)
{
    std::string r(s);
    for (char& c : r)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return r;
}

std::string grid4(std::string_view g)
{
    if (g.size() < 4)
        return {};
    return upper(g.substr(0, 4));
}

// Base call without portable decorations, for "same station" comparison.
std::string baseCall(std::string_view c)
{
    std::string s = upper(c);
    size_t best = std::string::npos, bestLen = 0, p = 0;
    while (p <= s.size()) {
        size_t sl = s.find('/', p);
        if (sl == std::string::npos)
            sl = s.size();
        if (sl - p > bestLen) {
            bestLen = sl - p;
            best = p;
        }
        p = sl + 1;
    }
    return best == std::string::npos ? s : s.substr(best, bestLen);
}

} // namespace

std::vector<AdifRecord> parseAdif(std::string_view t)
{
    std::vector<AdifRecord> out;
    AdifRecord cur;
    size_t i = 0;
    // Skip the header if present.
    {
        const std::string head = upper(t.substr(0, std::min<size_t>(t.size(), 1 << 16)));
        const size_t eoh = head.find("<EOH>");
        if (eoh != std::string::npos)
            i = eoh + 5;
        else if (!t.empty() && t[0] != '<')
            i = t.find('<');
    }
    while (i < t.size()) {
        const size_t lt = t.find('<', i);
        if (lt == std::string_view::npos)
            break;
        const size_t gt = t.find('>', lt);
        if (gt == std::string_view::npos)
            break;
        const std::string tag = upper(t.substr(lt + 1, gt - lt - 1));
        i = gt + 1;
        if (tag == "EOR") {
            if (!cur.empty())
                out.push_back(std::move(cur));
            cur.clear();
            continue;
        }
        const size_t c1 = tag.find(':');
        if (c1 == std::string::npos)
            continue;
        const size_t c2 = tag.find(':', c1 + 1);
        const int len = std::atoi(tag.substr(c1 + 1, c2 == std::string::npos ? std::string::npos : c2 - c1 - 1).c_str());
        if (len < 0 || i + static_cast<size_t>(len) > t.size())
            break;
        std::string v(t.substr(i, len));
        while (!v.empty() && std::isspace(static_cast<unsigned char>(v.back())))
            v.pop_back();
        cur[tag.substr(0, c1)] = v;
        i += len;
    }
    return out;
}

std::string bandForMHz(double m)
{
    struct B {
        double lo, hi;
        const char* name;
    };
    static const B bands[] = {{1.8, 2.0, "160m"},    {3.5, 4.0, "80m"},     {5.06, 5.45, "60m"},   {7.0, 7.3, "40m"},
                              {10.1, 10.15, "30m"},  {14.0, 14.35, "20m"},  {18.068, 18.168, "17m"},
                              {21.0, 21.45, "15m"},  {24.89, 24.99, "12m"}, {28.0, 29.7, "10m"},
                              {50.0, 54.0, "6m"},    {70.0, 71.0, "4m"},    {144.0, 148.0, "2m"}};
    for (const auto& b : bands)
        if (m >= b.lo && m <= b.hi)
            return b.name;
    return {};
}

std::string WorkedIndex::key(std::string_view a, std::string_view band)
{
    std::string k(a);
    if (!band.empty()) {
        k += '|';
        k += lower(band);
    }
    return k;
}

void WorkedIndex::clear()
{
    calls_.clear();
    entities_.clear();
    grids_.clear();
    qsos_ = 0;
}

void WorkedIndex::add(std::string_view callIn, std::string_view band, std::string_view grid, const CtyDatabase& cty)
{
    const std::string call = baseCall(callIn);
    if (call.empty())
        return;
    ++qsos_;
    calls_.insert(key(call, {}));
    if (!band.empty())
        calls_.insert(key(call, band));
    if (const auto ci = cty.lookup(callIn)) {
        const std::string e = std::to_string(ci->entity);
        entities_.insert(key(e, {}));
        if (!band.empty())
            entities_.insert(key(e, band));
    }
    const std::string g = grid4(grid);
    if (!g.empty()) {
        grids_.insert(key(g, {}));
        if (!band.empty())
            grids_.insert(key(g, band));
    }
}

int WorkedIndex::addAdif(std::string_view text, const CtyDatabase& cty)
{
    int n = 0;
    for (const auto& r : parseAdif(text)) {
        const auto c = r.find("CALL");
        if (c == r.end() || c->second.empty())
            continue;
        std::string band;
        if (const auto b = r.find("BAND"); b != r.end())
            band = lower(b->second);
        else if (const auto f = r.find("FREQ"); f != r.end())
            band = bandForMHz(parseDecimal(f->second));
        std::string grid;
        if (const auto g = r.find("GRIDSQUARE"); g != r.end())
            grid = g->second;
        add(c->second, band, grid, cty);
        ++n;
    }
    return n;
}

bool WorkedIndex::callWorked(std::string_view call, std::string_view band) const
{
    return calls_.count(key(baseCall(call), band)) > 0;
}

bool WorkedIndex::entityWorked(int entity, std::string_view band) const
{
    return entities_.count(key(std::to_string(entity), band)) > 0;
}

bool WorkedIndex::gridWorked(std::string_view grid, std::string_view band) const
{
    const std::string g = grid4(grid);
    return !g.empty() && grids_.count(key(g, band)) > 0;
}

Alert WorkedIndex::classify(std::string_view call, std::string_view grid, std::string_view band,
                            const CtyDatabase& cty, const AlertOptions& o) const
{
    if (call.empty() || call.front() == '<')
        return Alert::None;
    if (const auto ci = cty.lookup(call)) {
        if (o.newDxcc && !entityWorked(ci->entity))
            return Alert::NewDxcc;
        if (o.newDxccBand && !band.empty() && !entityWorked(ci->entity, band))
            return Alert::NewDxccBand;
    }
    if (grid4(grid).size() == 4) {
        if (o.newGrid && !gridWorked(grid))
            return Alert::NewGrid;
        if (o.newGridBand && !band.empty() && !gridWorked(grid, band))
            return Alert::NewGridBand;
    }
    if (o.newCall && !callWorked(call))
        return Alert::NewCall;
    if (o.newCallBand && !band.empty() && !callWorked(call, band))
        return Alert::NewCallBand;
    return Alert::None;
}

} // namespace ft8
