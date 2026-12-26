// SPDX-License-Identifier: GPL-3.0-or-later
#include "cty.hpp"
#include "decimal.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace ft8 {
namespace {

std::string trim(std::string_view s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a])))
        ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
        --b;
    return std::string(s.substr(a, b - a));
}

std::string upper(std::string_view s)
{
    std::string r(s);
    for (char& c : r)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return r;
}

bool isDigits(std::string_view s)
{
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
}

// Suffixes that do not change the entity.
bool isModifier(std::string_view s)
{
    static const char* const mods[] = {"P", "M", "MM", "AM", "QRP", "A", "R", "T", "LH", "J", "B", "N", "Y", "X"};
    if (s.size() == 1 && std::isdigit(static_cast<unsigned char>(s[0])))
        return true;
    for (const char* m : mods)
        if (s == m)
            return true;
    return false;
}

} // namespace

bool CtyDatabase::load(std::string_view text)
{
    entities_.clear();
    prefixes_.clear();
    exact_.clear();
    maxPrefixLen_ = 0;
    version_.clear();

    size_t pos = 0;
    while (pos < text.size()) {
        // Header: 8 colon-terminated fields.
        std::vector<std::string> f;
        size_t p = pos;
        while (f.size() < 8) {
            const size_t c = text.find(':', p);
            if (c == std::string_view::npos)
                return !entities_.empty();
            f.push_back(trim(text.substr(p, c - p)));
            p = c + 1;
        }
        const size_t end = text.find(';', p);
        if (end == std::string_view::npos)
            return !entities_.empty();
        const std::string_view list = text.substr(p, end - p);
        pos = end + 1;

        const bool dxcc = !f[7].empty() && f[7][0] != '*';
        DxccEntity e;
        e.name = f[0];
        e.cqZone = std::atoi(f[1].c_str());
        e.ituZone = std::atoi(f[2].c_str());
        e.continent = f[3];
        e.lat = parseDecimal(std::string(f[4]));
        e.lon = -parseDecimal(std::string(f[5]));   // cty.dat uses + for west
        e.prefix = f[7];
        int idx = -1;
        if (dxcc) {
            idx = static_cast<int>(entities_.size());
            entities_.push_back(e);
        }

        size_t q = 0;
        while (q < list.size()) {
            size_t comma = list.find(',', q);
            if (comma == std::string_view::npos)
                comma = list.size();
            std::string tok = trim(list.substr(q, comma - q));
            q = comma + 1;
            if (tok.empty())
                continue;
            Entry en{idx, e.cqZone, e.ituZone, e.continent};
            // Pull off the override decorations.
            std::string base;
            for (size_t i = 0; i < tok.size();) {
                const char ch = tok[i];
                auto grab = [&](char close) {
                    const size_t j = tok.find(close, i + 1);
                    std::string v = tok.substr(i + 1, (j == std::string::npos ? tok.size() : j) - i - 1);
                    i = j == std::string::npos ? tok.size() : j + 1;
                    return v;
                };
                if (ch == '(')
                    en.cq = std::atoi(grab(')').c_str());
                else if (ch == '[')
                    en.itu = std::atoi(grab(']').c_str());
                else if (ch == '{')
                    en.cont = grab('}');
                else if (ch == '<')
                    grab('>');
                else if (ch == '~')
                    grab('~');
                else {
                    base += ch;
                    ++i;
                }
            }
            if (base.empty())
                continue;
            if (base[0] == '=') {
                base = upper(base.substr(1));
                if (base.rfind("VER", 0) == 0 && isDigits(base.substr(3)))
                    version_ = base.substr(3);
                if (dxcc)
                    exact_[base] = en;
            } else if (dxcc) {
                base = upper(base);
                prefixes_[base] = en;
                maxPrefixLen_ = std::max(maxPrefixLen_, base.size());
            }
        }
    }
    return !entities_.empty();
}

std::optional<CallInfo> CtyDatabase::make(const Entry& e) const
{
    if (e.entity < 0)
        return std::nullopt;
    CallInfo ci;
    ci.entity = e.entity;
    ci.cqZone = e.cq;
    ci.ituZone = e.itu;
    ci.continent = e.cont;
    return ci;
}

std::optional<CallInfo> CtyDatabase::lookupPrefix(const std::string& call) const
{
    for (size_t n = std::min(call.size(), maxPrefixLen_); n > 0; --n) {
        const auto it = prefixes_.find(call.substr(0, n));
        if (it != prefixes_.end())
            return make(it->second);
    }
    return std::nullopt;
}

std::optional<CallInfo> CtyDatabase::lookup(std::string_view callIn) const
{
    std::string call = upper(trim(callIn));
    if (call.empty() || call[0] == '<' || entities_.empty())
        return std::nullopt;
    if (const auto it = exact_.find(call); it != exact_.end())
        return make(it->second);

    // Split portable forms.
    std::vector<std::string> parts;
    size_t s = 0;
    while (true) {
        const size_t sl = call.find('/', s);
        parts.push_back(call.substr(s, sl == std::string::npos ? std::string::npos : sl - s));
        if (sl == std::string::npos)
            break;
        s = sl + 1;
    }
    while (parts.size() > 1 && isModifier(parts.back()))
        parts.pop_back();
    if (parts.size() == 1) {
        if (const auto it = exact_.find(parts[0]); it != exact_.end())
            return make(it->second);
        return lookupPrefix(parts[0]);
    }
    // PREFIX/CALL or CALL/PREFIX: the shorter part names the location.
    const std::string& a = parts[0];
    const std::string& b = parts[1];
    const std::string& loc = a.size() <= b.size() ? a : b;
    return lookupPrefix(loc);
}

} // namespace ft8
