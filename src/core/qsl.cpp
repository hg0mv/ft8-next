// SPDX-License-Identifier: GPL-3.0-or-later
#include "qsl.hpp"
#include <utility>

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

std::string wavelogUrl(std::string_view base, std::string_view endpoint)
{
    const auto from = base.find_first_not_of(" \t\r\n");
    if (from == std::string_view::npos)
        return {};
    std::string url(base.substr(from, base.find_last_not_of(" \t\r\n") - from + 1));
    if (url.find("://") == std::string::npos)
        url = "https://" + url;
    const auto scheme = url.find("://");
    // Whatever was pasted after index.php is ours to fill in.
    if (const auto at = url.find("/index.php"); at != std::string::npos)
        url.erase(at);
    while (!url.empty() && url.back() == '/')
        url.pop_back();
    if (url.size() <= scheme + 3 || url.find("://") != scheme || url[scheme + 3] == '/')
        return {};   // no host left
    return url + "/index.php/api/" + std::string(endpoint);
}

// Wavelog answers in HTML fragments; show the words only.
static std::string plainText(std::string_view html)
{
    std::string out;
    bool tag = false;
    for (size_t i = 0; i < html.size(); ++i) {
        char c = html[i];
        if (c == '<') {
            tag = true;
            continue;
        }
        if (c == '>') {
            tag = false;
            c = ' ';
        } else if (tag) {
            continue;
        } else if (c == '&') {
            for (const auto& [name, plain] : {std::pair<std::string_view, char>{"&amp;", '&'}, {"&lt;", '<'},
                                              {"&gt;", '>'}, {"&quot;", '"'}, {"&#039;", '\''}})
                if (html.substr(i, name.size()) == name) {
                    c = plain;
                    i += name.size() - 1;
                    break;
                }
        } else if (static_cast<unsigned char>(c) < ' ') {
            c = ' ';
        }
        if (c != ' ' || (!out.empty() && out.back() != ' '))
            out += c;
    }
    for (auto at = out.find(" :"); at != std::string::npos; at = out.find(" :"))
        out.erase(at, 1);
    if (out.size() > 200) {
        size_t cut = 200;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80)
            --cut;   // not inside a letter
        out.resize(cut);
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

UploadOutcome wavelogOutcome(int http, std::string_view status, int count, std::string_view message)
{
    if (http == 201 && status == "created") {
        if (count != 0)   // -1: Wavelog before 1.9.1 does not say
            return {UploadOutcome::Ok, FT8_TR("Wavelog: feltöltve")};
        return {UploadOutcome::Fail, FT8_TR("Wavelog: elutasítva")};
    }
    if (http == 400 && status == "abort") {
        // Only the duplicate message has this untranslated shape.
        if (message.find("Date/Time: ") != std::string_view::npos && message.find(" Callsign: ") != std::string_view::npos
            && message.find(" Band: ") != std::string_view::npos)
            return {UploadOutcome::Duplicate, FT8_TR("Wavelog: már a naplóban volt")};
        return {UploadOutcome::Fail, FT8_TR("Wavelog: elutasítva"), plainText(message)};
    }
    if (http >= 500)
        return {UploadOutcome::Retry, FT8_TR("Wavelog: szerverhiba, később újra próbálom"),
                "HTTP " + std::to_string(http)};
    if (http == 0 || http == 429)
        return {UploadOutcome::Retry, FT8_TR("Wavelog: nincs kapcsolat, később újra próbálom")};
    if (http == 401 && message.find("station") != std::string_view::npos)
        return {UploadOutcome::Blocked, FT8_TR("Wavelog: hibás állomás, válaszd ki újra a beállításokban")};
    if (http == 401)
        return {UploadOutcome::Blocked, FT8_TR("Wavelog: hibás API-kulcs")};
    if (http == 403)
        return {UploadOutcome::Blocked, FT8_TR("Wavelog: az API-kulcs csak olvasásra jogosít")};
    return {UploadOutcome::Blocked, FT8_TR("Wavelog: ezen a címen nem a Wavelog API válaszol"),
            "HTTP " + std::to_string(http)};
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
