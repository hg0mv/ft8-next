// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - callsign -> DXCC entity lookup from a cty.dat country file
// (format by AD1C, https://www.country-files.com/).
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ft8 {

struct DxccEntity {
    std::string name;       // e.g. "Hungary"
    std::string prefix;     // primary prefix, e.g. "HA"
    std::string continent;  // EU, AS, AF, NA, SA, OC, AN
    int cqZone = 0;
    int ituZone = 0;
    double lat = 0;         // degrees north
    double lon = 0;         // degrees east
};

struct CallInfo {
    int entity = -1;        // index into CtyDatabase::entities()
    int cqZone = 0;         // after per-prefix overrides
    int ituZone = 0;
    std::string continent;
};

class CtyDatabase {
public:
    // Parse cty.dat text. Entities whose primary prefix starts with '*' are
    // not DXCC entities (WAE / CQ-only) and are skipped. Returns false if
    // nothing usable was found.
    bool load(std::string_view text);
    bool empty() const { return entities_.empty(); }
    const std::vector<DxccEntity>& entities() const { return entities_; }
    const std::string& version() const { return version_; }

    // Entity of a callsign, handling portable forms (DL/HG0MV, HG0MV/P,
    // W1AW/4, HG0MV/MM ...). Hashed calls ("<...>") give nullopt.
    std::optional<CallInfo> lookup(std::string_view call) const;

private:
    struct Entry {
        int entity;
        int cq, itu;
        std::string cont;
    };
    std::optional<CallInfo> lookupPrefix(const std::string& call) const;
    std::optional<CallInfo> make(const Entry& e) const;

    std::vector<DxccEntity> entities_;
    std::unordered_map<std::string, Entry> prefixes_;   // longest-match prefixes
    std::unordered_map<std::string, Entry> exact_;      // "=CALL" entries
    size_t maxPrefixLen_ = 0;
    std::string version_;
};

} // namespace ft8
