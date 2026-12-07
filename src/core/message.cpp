// SPDX-License-Identifier: GPL-3.0-or-later
#include "message.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>
#include <vector>

namespace ft8 {
namespace {

constexpr uint32_t kNTokens = 2063592;
constexpr uint32_t kMax22 = 4194304;
constexpr uint32_t kMaxGrid4 = 32400;

const std::string kA1 = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
const std::string kA2 = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
const std::string kA3 = "0123456789";
const std::string kA4 = " ABCDEFGHIJKLMNOPQRSTUVWXYZ";
const std::string kC38 = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/";
const std::string kC42 = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?";

int indexIn(const std::string& set, char c)
{
    const auto p = set.find(c);
    return p == std::string::npos ? -1 : static_cast<int>(p);
}

void putBits(Payload& p, int& pos, uint64_t value, int n)
{
    for (int i = n - 1; i >= 0; --i)
        p[pos++] = static_cast<uint8_t>((value >> i) & 1);
}

uint64_t getBits(const Payload& p, int pos, int n)
{
    uint64_t v = 0;
    for (int i = 0; i < n; ++i)
        v = (v << 1) | p[pos + i];
    return v;
}

std::vector<std::string> split(const std::string& s)
{
    std::vector<std::string> out;
    std::istringstream is(s);
    std::string t;
    while (is >> t)
        out.push_back(t);
    return out;
}

std::string trim(const std::string& s)
{
    const auto b = s.find_first_not_of(' ');
    if (b == std::string::npos)
        return {};
    const auto e = s.find_last_not_of(' ');
    return s.substr(b, e - b + 1);
}

bool allOf(const std::string& s, int (*pred)(int))
{
    return !s.empty() && std::all_of(s.begin(), s.end(), [&](char c) { return pred(static_cast<unsigned char>(c)); });
}

bool isBracketed(const std::string& s)
{
    return s.size() > 2 && s.front() == '<' && s.back() == '>';
}

std::string unbracket(const std::string& s)
{
    return isBracketed(s) ? s.substr(1, s.size() - 2) : s;
}

// Base call -> 6-character aligned form, or empty if not a standard call.
std::string alignStandard(std::string c)
{
    if (c.rfind("3DA0", 0) == 0 && c.size() > 4)
        c = "3D0" + c.substr(4);
    else if (c.rfind("3X", 0) == 0 && c.size() > 2 && std::isalpha(static_cast<unsigned char>(c[2])))
        c = "Q" + c.substr(2);
    if (c.size() < 3 || c.size() > 6)
        return {};
    std::string a;
    if (std::isdigit(static_cast<unsigned char>(c[2])))
        a = c;
    else if (std::isdigit(static_cast<unsigned char>(c[1])) && c.size() <= 5)
        a = " " + c;
    else
        return {};
    a.resize(6, ' ');
    if (indexIn(kA1, a[0]) < 0 || indexIn(kA2, a[1]) < 0 || indexIn(kA3, a[2]) < 0)
        return {};
    for (int i = 3; i < 6; ++i)
        if (indexIn(kA4, a[i]) < 0)
            return {};
    // A trailing letter block must not be followed by a digit etc. (checked by A4)
    return a;
}

// Split "K1ABC/P" -> ("K1ABC", 'P'); suffix is 0 if none.
std::pair<std::string, char> splitSuffix(const std::string& c)
{
    if (c.size() > 2 && (c.compare(c.size() - 2, 2, "/P") == 0 || c.compare(c.size() - 2, 2, "/R") == 0))
        return {c.substr(0, c.size() - 2), c.back()};
    return {c, 0};
}

std::optional<uint32_t> pack28(const std::string& tok, CallsignHashTable* ht)
{
    if (tok == "DE")
        return 0;
    if (tok == "QRZ")
        return 1;
    if (tok == "CQ")
        return 2;
    if (tok.rfind("CQ ", 0) == 0) {
        const std::string mod = tok.substr(3);
        if (mod.size() == 3 && allOf(mod, isdigit))
            return 3 + static_cast<uint32_t>(std::stoi(mod));
        if (mod.size() >= 1 && mod.size() <= 4 && allOf(mod, isupper)) {
            uint32_t m = 0;
            for (char c : mod)
                m = 27 * m + static_cast<uint32_t>(indexIn(kA4, c));
            return 1003 + m;
        }
        return std::nullopt;
    }
    if (isBracketed(tok)) {
        const std::string call = unbracket(tok);
        if (ht)
            ht->add(call);
        return kNTokens + CallsignHashTable::hash(call, 22);
    }
    const std::string a = alignStandard(tok);
    if (a.empty())
        return std::nullopt;
    if (ht)
        ht->add(tok);
    uint32_t n = static_cast<uint32_t>(indexIn(kA1, a[0]));
    n = n * 36 + static_cast<uint32_t>(indexIn(kA2, a[1]));
    n = n * 10 + static_cast<uint32_t>(indexIn(kA3, a[2]));
    n = n * 27 + static_cast<uint32_t>(indexIn(kA4, a[3]));
    n = n * 27 + static_cast<uint32_t>(indexIn(kA4, a[4]));
    n = n * 27 + static_cast<uint32_t>(indexIn(kA4, a[5]));
    return kNTokens + kMax22 + n;
}

std::string hashedName(uint32_t h, int bits, CallsignHashTable* ht)
{
    if (ht)
        if (auto c = ht->lookup(h, bits))
            return "<" + *c + ">";
    return "<...>";
}

std::string unpack28(uint32_t n, CallsignHashTable* ht)
{
    if (n == 0)
        return "DE";
    if (n == 1)
        return "QRZ";
    if (n == 2)
        return "CQ";
    if (n < 1003) {
        char buf[8];
        std::snprintf(buf, sizeof buf, "CQ %03u", n - 3);
        return buf;
    }
    if (n < kNTokens) {
        uint32_t m = n - 1003;
        std::string s(4, ' ');
        for (int i = 3; i >= 0; --i) {
            s[i] = kA4[m % 27];
            m /= 27;
        }
        return "CQ " + trim(s);
    }
    n -= kNTokens;
    if (n < kMax22)
        return hashedName(n, 22, ht);
    n -= kMax22;
    std::string s(6, ' ');
    s[5] = kA4[n % 27]; n /= 27;
    s[4] = kA4[n % 27]; n /= 27;
    s[3] = kA4[n % 27]; n /= 27;
    s[2] = kA3[n % 10]; n /= 10;
    s[1] = kA2[n % 36]; n /= 36;
    s[0] = kA1[n % 37];
    std::string c = trim(s);
    if (c.rfind("3D0", 0) == 0 && c.size() > 3)
        c = "3DA0" + c.substr(3);
    else if (c.size() > 1 && c[0] == 'Q' && std::isalpha(static_cast<unsigned char>(c[1])))
        c = "3X" + c.substr(1);
    if (ht)
        ht->add(c);
    return c;
}

bool isReport(const std::string& s, int& db)
{
    if (s.size() < 2 || s.size() > 3 || (s[0] != '+' && s[0] != '-'))
        return false;
    if (!allOf(s.substr(1), isdigit))
        return false;
    db = std::stoi(s);
    return true;
}

// Parse the call/CQ prefix tokens. Returns number of tokens consumed for "first" field.
int firstFieldTokens(const std::vector<std::string>& t)
{
    if (t.size() >= 3 && t[0] == "CQ") {
        const std::string& m = t[1];
        const bool modifier = (m.size() == 3 && allOf(m, isdigit)) || (m.size() <= 4 && allOf(m, isupper));
        if (modifier)
            return 2;
    }
    return 1;
}

std::optional<Payload> packStandard(const std::vector<std::string>& t, CallsignHashTable* ht)
{
    const int nf = firstFieldTokens(t);
    if (static_cast<int>(t.size()) < nf + 1)
        return std::nullopt;
    const std::string first = nf == 2 ? t[0] + " " + t[1] : t[0];
    const std::string second = t[nf];
    std::vector<std::string> rest(t.begin() + nf + 1, t.end());

    auto [b1, s1] = splitSuffix(first);
    auto [b2, s2] = splitSuffix(second);
    if (s1 && s2 && s1 != s2)
        return std::nullopt;
    const char suffix = s1 ? s1 : s2;
    const int i3 = suffix == 'P' ? 2 : 1;

    const auto n1 = pack28(b1, ht);
    const auto n2 = pack28(b2, ht);
    if (!n1 || !n2 || *n2 < kNTokens)      // second field must be a callsign
        return std::nullopt;

    uint32_t g15 = kMaxGrid4 + 1;
    int ir = 0;
    if (rest.size() == 1) {
        const std::string& r = rest[0];
        int db = 0;
        if (r == "RRR")
            g15 = kMaxGrid4 + 2;
        else if (r == "RR73")
            g15 = kMaxGrid4 + 3;
        else if (r == "73")
            g15 = kMaxGrid4 + 4;
        else if (isGrid4(r)) {
            g15 = static_cast<uint32_t>(((r[0] - 'A') * 18 + (r[1] - 'A')) * 100 + (r[2] - '0') * 10 + (r[3] - '0'));
        } else if (isReport(r, db)) {
            g15 = kMaxGrid4 + static_cast<uint32_t>(std::clamp(db, -30, 49) + 35);
        } else if (r.size() >= 3 && r[0] == 'R' && isReport(r.substr(1), db)) {
            g15 = kMaxGrid4 + static_cast<uint32_t>(std::clamp(db, -30, 49) + 35);
            ir = 1;
        } else
            return std::nullopt;
    } else if (rest.size() == 2 && rest[0] == "R" && isGrid4(rest[1])) {
        const std::string& r = rest[1];
        g15 = static_cast<uint32_t>(((r[0] - 'A') * 18 + (r[1] - 'A')) * 100 + (r[2] - '0') * 10 + (r[3] - '0'));
        ir = 1;
    } else if (!rest.empty())
        return std::nullopt;

    Payload p{};
    int pos = 0;
    putBits(p, pos, *n1, 28);
    putBits(p, pos, s1 ? 1 : 0, 1);
    putBits(p, pos, *n2, 28);
    putBits(p, pos, s2 ? 1 : 0, 1);
    putBits(p, pos, static_cast<uint64_t>(ir), 1);
    putBits(p, pos, g15, 15);
    putBits(p, pos, static_cast<uint64_t>(i3), 3);
    return p;
}

std::optional<Payload> packNonStandard(const std::vector<std::string>& t, CallsignHashTable* ht)
{
    int icq = 0, iflip = 0, nrpt = 0;
    std::string plain, hashed;
    if (t.size() == 2 && t[0] == "CQ") {
        icq = 1;
        plain = unbracket(t[1]);
    } else if (t.size() == 2 || t.size() == 3) {
        if (t.size() == 3) {
            if (t[2] == "RRR") nrpt = 1;
            else if (t[2] == "RR73") nrpt = 2;
            else if (t[2] == "73") nrpt = 3;
            else return std::nullopt;
        }
        // The bracketed (or the standard) call is hashed, the other goes in plain.
        const bool firstHashed = isBracketed(t[0]) || (!isBracketed(t[1]) && isStandardCallsign(t[0]));
        if (firstHashed) {
            hashed = unbracket(t[0]);
            plain = unbracket(t[1]);
            iflip = 0;
        } else {
            hashed = unbracket(t[1]);
            plain = unbracket(t[0]);
            iflip = 1;
        }
    } else
        return std::nullopt;

    auto hasDigit = [](const std::string& c) { return std::any_of(c.begin(), c.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)) != 0; }); };
    if (plain.empty() || plain.size() > 11 || !hasDigit(plain) || (!hashed.empty() && !hasDigit(hashed)))
        return std::nullopt;
    uint64_t n58 = 0;
    for (char c : plain) {
        const int j = indexIn(kC38, c);
        if (j < 0)
            return std::nullopt;
        n58 = n58 * 38 + static_cast<uint64_t>(j);
    }
    if (ht) {
        ht->add(plain);
        if (!hashed.empty())
            ht->add(hashed);
    }
    const uint32_t h12 = hashed.empty() ? 0 : CallsignHashTable::hash(hashed, 12);
    Payload p{};
    int pos = 0;
    putBits(p, pos, h12, 12);
    putBits(p, pos, n58, 58);
    putBits(p, pos, static_cast<uint64_t>(iflip), 1);
    putBits(p, pos, static_cast<uint64_t>(nrpt), 2);
    putBits(p, pos, static_cast<uint64_t>(icq), 1);
    putBits(p, pos, 4, 3);
    return p;
}

std::optional<Payload> packTelemetry(const std::string& s)
{
    if (s.empty() || s.size() > 18 || !allOf(s, isxdigit))
        return std::nullopt;
    std::string h = std::string(18 - s.size(), '0') + s;
    if (h[0] > '7')
        return std::nullopt;
    unsigned __int128 v = 0;
    for (char c : h)
        v = (v << 4) | static_cast<unsigned>(std::stoi(std::string(1, c), nullptr, 16));
    Payload p{};
    for (int i = 0; i < 71; ++i)
        p[i] = static_cast<uint8_t>((v >> (70 - i)) & 1);
    int pos = 71;
    putBits(p, pos, 5, 3);
    putBits(p, pos, 0, 3);
    return p;
}

std::optional<Payload> packFreeText(const std::string& s)
{
    if (s.size() > 13)
        return std::nullopt;
    std::string f = s;
    f.resize(13, ' ');
    unsigned __int128 v = 0;
    for (char c : f) {
        const int j = indexIn(kC42, c);
        if (j < 0)
            return std::nullopt;
        v = v * 42 + static_cast<unsigned>(j);
    }
    Payload p{};
    for (int i = 0; i < 71; ++i)
        p[i] = static_cast<uint8_t>((v >> (70 - i)) & 1);
    // n3 = 0, i3 = 0
    return p;
}

std::string formatReport(int db)
{
    char buf[8];
    std::snprintf(buf, sizeof buf, "%+03d", db);
    return buf;
}

} // namespace

// ---------------------------------------------------------------------------

uint32_t CallsignHashTable::hash(const std::string& call, int bits)
{
    std::string c = call.substr(0, 11);
    c.resize(11, ' ');
    uint64_t n = 0;
    for (char ch : c) {
        int j = indexIn(kC38, ch);
        if (j < 0)
            j = 0;
        n = n * 38 + static_cast<uint64_t>(j);
    }
    return static_cast<uint32_t>((47055833459ULL * n) >> (64 - bits));
}

void CallsignHashTable::add(const std::string& call)
{
    if (call.empty() || call.find('<') != std::string::npos || call.find('.') != std::string::npos)
        return;
    std::lock_guard<std::mutex> lock(mutex_);
    h22_[hash(call, 22)] = call;
}

std::optional<std::string> CallsignHashTable::lookup(uint32_t h, int bits) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (bits == 22) {
        auto it = h22_.find(h);
        if (it != h22_.end())
            return it->second;
        return std::nullopt;
    }
    // 10/12-bit hashes are the top bits of the 22-bit hash.
    for (const auto& [h22, call] : h22_)
        if ((h22 >> (22 - bits)) == h)
            return call;
    return std::nullopt;
}

bool isGrid4(const std::string& r)
{
    return r.size() == 4 && r[0] >= 'A' && r[0] <= 'R' && r[1] >= 'A' && r[1] <= 'R' &&
           std::isdigit(static_cast<unsigned char>(r[2])) && std::isdigit(static_cast<unsigned char>(r[3])) &&
           r != "RR73";
}

bool isStandardCallsign(const std::string& s)
{
    auto [base, suffix] = splitSuffix(s);
    (void)suffix;
    return !alignStandard(base).empty();
}

std::string normaliseMessage(const std::string& text)
{
    std::string up;
    for (char c : text)
        up += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    std::string out;
    for (const auto& t : split(up)) {
        if (!out.empty())
            out += ' ';
        out += t;
    }
    return out;
}

std::optional<Payload> packMessage(const std::string& text, CallsignHashTable* ht)
{
    const std::string msg = normaliseMessage(text);
    if (msg.empty())
        return std::nullopt;
    const auto t = split(msg);
    if (t.size() >= 2) {
        if (auto p = packStandard(t, ht))
            return p;
        if (auto p = packNonStandard(t, ht))
            return p;
    }
    if (t.size() == 1)
        if (auto p = packTelemetry(t[0]); p && msg.size() == 18)
            return p;
    return packFreeText(msg);
}

DecodedMessage unpackMessage(const Payload& p, CallsignHashTable* ht)
{
    DecodedMessage d;
    const int i3 = static_cast<int>(getBits(p, 74, 3));
    const int n3 = static_cast<int>(getBits(p, 71, 3));

    if (i3 == 0 && n3 == 0) {
        unsigned __int128 v = 0;
        for (int i = 0; i < 71; ++i)
            v = (v << 1) | p[i];
        std::string s(13, ' ');
        for (int i = 12; i >= 0; --i) {
            s[i] = kC42[static_cast<int>(v % 42)];
            v /= 42;
        }
        d.type = MessageType::FreeText;
        d.text = trim(s);
        return d;
    }
    if (i3 == 0 && n3 == 5) {
        unsigned __int128 v = 0;
        for (int i = 0; i < 71; ++i)
            v = (v << 1) | p[i];
        std::string s(18, '0');
        for (int i = 17; i >= 0; --i) {
            s[i] = "0123456789ABCDEF"[static_cast<int>(v & 15)];
            v >>= 4;
        }
        const auto nz = s.find_first_not_of('0');
        d.type = MessageType::Telemetry;
        d.text = nz == std::string::npos ? "0" : s.substr(nz);
        return d;
    }
    if (i3 == 0 && n3 == 1) {
        // DXpedition: c28 c28 h10 r5
        const auto c1 = unpack28(static_cast<uint32_t>(getBits(p, 0, 28)), ht);
        const auto c2 = unpack28(static_cast<uint32_t>(getBits(p, 28, 28)), ht);
        const auto h10 = static_cast<uint32_t>(getBits(p, 56, 10));
        const int r5 = static_cast<int>(getBits(p, 66, 5));
        d.type = MessageType::DXpedition;
        d.text = c1 + " RR73; " + c2 + " " + hashedName(h10, 10, ht) + " " + formatReport(2 * r5 - 30);
        return d;
    }
    if (i3 == 1 || i3 == 2) {
        const auto n1 = static_cast<uint32_t>(getBits(p, 0, 28));
        const int s1 = static_cast<int>(getBits(p, 28, 1));
        const auto n2 = static_cast<uint32_t>(getBits(p, 29, 28));
        const int s2 = static_cast<int>(getBits(p, 57, 1));
        const int ir = static_cast<int>(getBits(p, 58, 1));
        const auto g15 = static_cast<uint32_t>(getBits(p, 59, 15));
        const std::string suf = i3 == 2 ? "/P" : "/R";
        std::string c1 = unpack28(n1, ht);
        std::string c2 = unpack28(n2, ht);
        if (s1 && c1.rfind("CQ", 0) != 0)
            c1 += suf;
        if (s2)
            c2 += suf;
        std::string extra;
        if (g15 < kMaxGrid4) {
            uint32_t g = g15;
            std::string grid(4, ' ');
            grid[3] = static_cast<char>('0' + g % 10); g /= 10;
            grid[2] = static_cast<char>('0' + g % 10); g /= 10;
            grid[1] = static_cast<char>('A' + g % 18); g /= 18;
            grid[0] = static_cast<char>('A' + g % 18);
            extra = ir ? "R " + grid : grid;
        } else {
            const uint32_t n = g15 - kMaxGrid4;
            if (n == 1) extra = "";
            else if (n == 2) extra = "RRR";
            else if (n == 3) extra = "RR73";
            else if (n == 4) extra = "73";
            else extra = (ir ? "R" : "") + formatReport(static_cast<int>(n) - 35);
        }
        d.type = MessageType::Standard;
        d.text = c1 + " " + c2 + (extra.empty() ? "" : " " + extra);
        return d;
    }
    if (i3 == 4) {
        const auto h12 = static_cast<uint32_t>(getBits(p, 0, 12));
        uint64_t n58 = getBits(p, 12, 58);
        const int iflip = static_cast<int>(getBits(p, 70, 1));
        const int nrpt = static_cast<int>(getBits(p, 71, 2));
        const int icq = static_cast<int>(getBits(p, 73, 1));
        std::string s(11, ' ');
        for (int i = 10; i >= 0; --i) {
            s[i] = kC38[n58 % 38];
            n58 /= 38;
        }
        const std::string plain = trim(s);
        if (ht)
            ht->add(plain);
        d.type = MessageType::NonStandard;
        if (icq) {
            d.text = "CQ " + plain;
            return d;
        }
        const std::string hashed = hashedName(h12, 12, ht);
        d.text = iflip ? plain + " " + hashed : hashed + " " + plain;
        static const char* rpt[] = {"", " RRR", " RR73", " 73"};
        d.text += rpt[nrpt];
        return d;
    }
    char buf[48];
    std::snprintf(buf, sizeof buf, "[nem támogatott típus %d.%d]", i3, n3);
    d.type = MessageType::Unsupported;
    d.text = buf;
    return d;
}

} // namespace ft8
