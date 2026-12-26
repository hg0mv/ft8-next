// SPDX-License-Identifier: GPL-3.0-or-later
#include "http.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>
#include <vector>

namespace ft8 {
namespace {

std::string lower(std::string s)
{
    for (auto& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool digits(std::string_view s)
{
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); });
}

std::optional<std::array<int, 4>> ipv4(std::string_view s)
{
    std::array<int, 4> out{};
    for (int i = 0; i < 4; ++i) {
        const size_t end = i < 3 ? s.find('.') : s.size();
        if (end == std::string_view::npos || end > 3 || !digits(s.substr(0, end)))
            return std::nullopt;
        out[i] = std::stoi(std::string(s.substr(0, end)));
        if (out[i] > 255)
            return std::nullopt;
        s.remove_prefix(std::min(end + 1, s.size()));
    }
    return out;
}

} // namespace

HttpParse parseHttpRequest(std::string_view in, HttpRequest& out)
{
    const size_t end = in.find("\r\n\r\n");
    if (end == std::string_view::npos)
        return in.size() > kHttpMaxHeader ? HttpParse::Bad : HttpParse::Incomplete;
    if (end > kHttpMaxHeader)
        return HttpParse::Bad;
    const std::string_view head = in.substr(0, end + 2);
    size_t eol = head.find("\r\n");
    const std::string_view first = head.substr(0, eol);
    const size_t a = first.find(' '), b = first.rfind(' ');
    if (a == std::string_view::npos || b == a || first.substr(b + 1).rfind("HTTP/1.", 0) != 0)
        return HttpParse::Bad;
    HttpRequest r;
    r.method = first.substr(0, a);
    r.path = first.substr(a + 1, b - a - 1);
    if (r.method.empty() || r.path.empty() || r.path[0] != '/' || r.path.find(' ') != std::string::npos)
        return HttpParse::Bad;
    r.path = r.path.substr(0, r.path.find('?'));
    for (size_t pos = eol + 2; pos < head.size(); pos = eol + 2) {
        eol = head.find("\r\n", pos);
        const std::string_view line = head.substr(pos, eol - pos);
        const size_t colon = line.find(':');
        if (colon == std::string_view::npos || colon == 0)
            return HttpParse::Bad;
        std::string_view value = line.substr(colon + 1);
        while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
            value.remove_prefix(1);
        r.headers[lower(std::string(line.substr(0, colon)))] = value;
    }
    if (r.headers.count("transfer-encoding"))
        return HttpParse::Bad;
    size_t length = 0;
    if (const auto it = r.headers.find("content-length"); it != r.headers.end()) {
        if (!digits(it->second) || it->second.size() > 6)
            return HttpParse::Bad;
        length = std::stoul(it->second);
        if (length > kHttpMaxBody)
            return HttpParse::Bad;
    }
    if (in.size() < end + 4 + length)
        return HttpParse::Incomplete;
    r.body = in.substr(end + 4, length);
    out = std::move(r);
    return HttpParse::Ok;
}

bool isLocalAddress(std::string_view ip)
{
    std::string s = lower(std::string(ip.substr(0, ip.find('%'))));
    if (s.rfind("::ffff:", 0) == 0)
        s.erase(0, 7);
    if (const auto v = ipv4(s)) {
        const auto [a, b, c, d] = *v;
        return a == 127 || a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) ||
               (a == 169 && b == 254) || (a == 100 && b >= 64 && b <= 127);
    }
    if (s == "::1")
        return true;
    if (s.find(':') == std::string::npos || s.size() < 4)
        return false;
    // fc00::/7 and fe80::/10
    return s.rfind("fc", 0) == 0 || s.rfind("fd", 0) == 0 || s.rfind("fe8", 0) == 0 || s.rfind("fe9", 0) == 0 ||
           s.rfind("fea", 0) == 0 || s.rfind("feb", 0) == 0;
}

bool isLocalHostHeader(std::string_view host)
{
    std::string h = lower(std::string(host));
    if (!h.empty() && h[0] == '[') {
        const size_t close = h.find(']');
        return close != std::string::npos && isLocalAddress(std::string_view(h).substr(1, close - 1));
    }
    h = h.substr(0, h.find(':'));
    if (h.empty())
        return false;
    if (ipv4(h))
        return isLocalAddress(h);
    auto ends = [&h](const std::string& tail) {
        return h.size() > tail.size() && h.compare(h.size() - tail.size(), tail.size(), tail) == 0;
    };
    return h.find('.') == std::string::npos || ends(".local") || ends(".lan") || ends(".ts.net");
}

} // namespace ft8
