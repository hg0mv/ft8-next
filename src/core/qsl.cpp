// SPDX-License-Identifier: GPL-3.0-or-later
#include "qsl.hpp"

#include <cctype>
#include <cstdlib>

namespace ft8 {
namespace {

std::string urlDecode(std::string_view s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out += ' ';
        } else if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1]))
                   && std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            out += static_cast<char>(std::strtol(std::string(s.substr(i + 1, 2)).c_str(), nullptr, 16));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

std::string upper(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

std::map<std::string, std::string> parseQrzResponse(std::string_view body)
{
    std::map<std::string, std::string> r;
    while (!body.empty() && std::isspace(static_cast<unsigned char>(body.back())))
        body.remove_suffix(1);
    size_t p = 0;
    while (p <= body.size()) {
        size_t amp = body.find('&', p);
        if (amp == std::string_view::npos)
            amp = body.size();
        const std::string_view kv = body.substr(p, amp - p);
        const size_t eq = kv.find('=');
        if (eq != std::string_view::npos)
            r[upper(std::string(kv.substr(0, eq)))] = urlDecode(kv.substr(eq + 1));
        p = amp + 1;
    }
    return r;
}

UploadOutcome qrzOutcome(const std::map<std::string, std::string>& r)
{
    const auto get = [&](const char* k) {
        const auto it = r.find(k);
        return it == r.end() ? std::string() : it->second;
    };
    const std::string result = upper(get("RESULT"));
    const std::string reason = get("REASON");
    if (result == "OK" || result == "REPLACE")
        return {UploadOutcome::Ok, FT8_TR("QRZ: feltöltve")};
    if (result == "AUTH")
        return {UploadOutcome::Fail, FT8_TR("QRZ: a kulcs nem jogosult (érvénytelen kulcs vagy nincs előfizetés)")};
    if (result == "FAIL") {
        const std::string lr = upper(reason);
        if (lr.find("DUPLICATE") != std::string::npos)
            return {UploadOutcome::Duplicate, FT8_TR("QRZ: már a naplóban volt")};
        if (lr.find("INVALID API KEY") != std::string::npos || lr.find("KEY") != std::string::npos)
            return {UploadOutcome::Fail, FT8_TR("QRZ: érvénytelen API kulcs")};
        return {UploadOutcome::Fail, FT8_TR("QRZ: elutasítva"), reason};
    }
    return {UploadOutcome::Retry, FT8_TR("QRZ: váratlan válasz, később újra próbálom")};
}

UploadOutcome tqslOutcome(int code)
{
    switch (code) {
    case 0: return {UploadOutcome::Ok, FT8_TR("LoTW: feltöltve")};
    case 8: return {UploadOutcome::Duplicate, FT8_TR("LoTW: már fel volt töltve")};
    case 9: return {UploadOutcome::Ok, FT8_TR("LoTW: feltöltve (egy része már fent volt)")};
    case 1: return {UploadOutcome::Fail, FT8_TR("LoTW: a TQSL-ben megszakítva")};
    case 2: return {UploadOutcome::Fail, FT8_TR("LoTW: a LoTW elutasította")};
    case 3: return {UploadOutcome::Retry, FT8_TR("LoTW: váratlan szerverválasz, később újra próbálom")};
    case 4:
    case 5: return {UploadOutcome::Fail, FT8_TR("LoTW: TQSL hiba (tanúsítvány vagy állomáshely?)")};
    case 6:
    case 7: return {UploadOutcome::Fail, FT8_TR("LoTW: a TQSL nem tudta megnyitni a fájlt")};
    case 10: return {UploadOutcome::Fail, FT8_TR("LoTW: hibás TQSL parancs")};
    case 11: return {UploadOutcome::Retry, FT8_TR("LoTW: nincs kapcsolat, később újra próbálom")};
    default: return {UploadOutcome::Fail, FT8_TR("LoTW: ismeretlen TQSL hiba"), std::to_string(code)};
    }
}

std::vector<std::string> parseStationLocations(std::string_view xml)
{
    std::vector<std::string> out;
    size_t p = 0;
    while ((p = xml.find("<StationData", p)) != std::string_view::npos) {
        const size_t end = xml.find('>', p);
        if (end == std::string_view::npos)
            break;
        const std::string_view tag = xml.substr(p, end - p);
        const size_t n = tag.find("name=\"");
        if (n != std::string_view::npos) {
            const size_t q = tag.find('"', n + 6);
            if (q != std::string_view::npos) {
                std::string name(tag.substr(n + 6, q - n - 6));
                // XML entities that can appear in a location name.
                for (auto [ent, ch] : {std::pair{"&amp;", "&"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&lt;", "<"}, {"&gt;", ">"}}) {
                    size_t k;
                    while ((k = name.find(ent)) != std::string::npos)
                        name.replace(k, std::string_view(ent).size(), ch);
                }
                out.push_back(name);
            }
        }
        p = end;
    }
    return out;
}

} // namespace ft8
