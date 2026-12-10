// SPDX-License-Identifier: GPL-3.0-or-later
#include "adif.hpp"

#include <algorithm>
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

bool sameName(std::string_view a, std::string_view b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::toupper(static_cast<unsigned char>(x)) == std::toupper(static_cast<unsigned char>(y));
           });
}

} // namespace

std::string AdifQso::get(std::string_view name) const
{
    for (const auto& f : fields)
        if (sameName(f.name, name))
            return f.value;
    return {};
}

bool AdifQso::has(std::string_view name) const
{
    return std::any_of(fields.begin(), fields.end(), [&](const AdifField& f) { return sameName(f.name, name); });
}

void AdifQso::set(std::string_view name, std::string_view value)
{
    if (value.empty()) {
        erase(name);
        return;
    }
    for (auto& f : fields)
        if (sameName(f.name, name)) {
            f.value = std::string(value);
            return;
        }
    fields.push_back({upper(name), std::string(value), {}});
}

void AdifQso::erase(std::string_view name)
{
    fields.erase(std::remove_if(fields.begin(), fields.end(), [&](const AdifField& f) { return sameName(f.name, name); }),
                 fields.end());
}

std::string AdifQso::mode() const
{
    const std::string sub = get("SUBMODE");
    return sub.empty() ? get("MODE") : sub;
}

void AdifQso::setMode(std::string_view m)
{
    const std::string u = upper(m);
    if (u == "FT4") {
        set("MODE", "MFSK");
        set("SUBMODE", "FT4");
    } else {
        set("MODE", u);
        erase("SUBMODE");
    }
}

std::string AdifQso::startKey() const
{
    std::string d = get("QSO_DATE"), t = get("TIME_ON");
    d.resize(8, '0');
    t.resize(6, '0');
    return d + t;
}

AdifLog parseAdifLog(std::string_view t)
{
    AdifLog log;
    size_t i = 0;
    if (!t.empty() && t[0] != '<') {
        // A header is any text before the first '<', ended by <EOH>.
        const std::string head = upper(t);
        const size_t eoh = head.find("<EOH>");
        if (eoh != std::string::npos) {
            i = eoh + 5;
            while (i < t.size() && (t[i] == '\r' || t[i] == '\n'))
                ++i;
            log.header = std::string(t.substr(0, i));
            if (log.header.back() != '\n')
                log.header += '\n';
        }
    }
    AdifQso cur;
    while (i < t.size()) {
        const size_t lt = t.find('<', i);
        if (lt == std::string_view::npos)
            break;
        const size_t gt = t.find('>', lt);
        if (gt == std::string_view::npos)
            break;
        const std::string tag(t.substr(lt + 1, gt - lt - 1));
        i = gt + 1;
        const std::string utag = upper(tag);
        if (utag == "EOR") {
            if (!cur.fields.empty())
                log.qsos.push_back(std::move(cur));
            cur = {};
            continue;
        }
        if (utag == "EOH" && log.header.empty() && log.qsos.empty()) {
            // Header without leading text: what we took for fields belongs to it.
            while (i < t.size() && (t[i] == '\r' || t[i] == '\n'))
                ++i;
            log.header = std::string(t.substr(0, i));
            if (log.header.back() != '\n')
                log.header += '\n';
            cur = {};
            continue;
        }
        const size_t c1 = tag.find(':');
        if (c1 == std::string::npos)
            continue;
        const size_t c2 = tag.find(':', c1 + 1);
        const std::string lenStr = tag.substr(c1 + 1, c2 == std::string::npos ? std::string::npos : c2 - c1 - 1);
        const long len = std::strtol(lenStr.c_str(), nullptr, 10);
        if (len < 0 || i + static_cast<size_t>(len) > t.size())
            break;
        AdifField f;
        f.name = upper(tag.substr(0, c1));
        f.value = std::string(t.substr(i, static_cast<size_t>(len)));
        while (!f.value.empty() && std::isspace(static_cast<unsigned char>(f.value.back())))
            f.value.pop_back();
        if (c2 != std::string::npos)
            f.type = tag.substr(c2 + 1);
        i += static_cast<size_t>(len);
        if (!f.name.empty())
            cur.fields.push_back(std::move(f));
    }
    return log;
}

std::string adifRecordText(const AdifQso& q)
{
    std::string r;
    for (const auto& f : q.fields) {
        if (f.value.empty() || f.name.empty())
            continue;
        r += '<';
        r += f.name;
        r += ':';
        r += std::to_string(f.value.size());
        if (!f.type.empty()) {
            r += ':';
            r += f.type;
        }
        r += '>';
        r += f.value;
        r += ' ';
    }
    r += "<EOR>";
    return r;
}

std::string defaultAdifHeader()
{
    return "FT-8 Next ADIF log\n<ADIF_VER:5>3.1.4 <PROGRAMID:9>FT-8 Next <EOH>\n";
}

std::string writeAdifLog(const AdifLog& log)
{
    std::string out = log.header.empty() ? defaultAdifHeader() : log.header;
    for (const auto& q : log.qsos) {
        out += adifRecordText(q);
        out += '\n';
    }
    return out;
}

} // namespace ft8
