// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - "worked before" index from ADIF logs and the alert it gives
// for a newly heard station.
#pragma once
#include "cty.hpp"

#include <map>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace ft8 {

// One ADIF record: upper-case field name -> value.
using AdifRecord = std::map<std::string, std::string>;

// Parse ADIF text (header skipped, <EOR>-terminated records).
std::vector<AdifRecord> parseAdif(std::string_view text);

// Amateur band name ("20m", ...) of a frequency in MHz; empty if none.
std::string bandForMHz(double mhz);

// Most important first.
enum class Alert {
    None = 0,
    NewCallBand,    // call worked, but not on this band
    NewCall,        // call never worked
    NewGridBand,
    NewGrid,
    NewDxccBand,
    NewDxcc,
};

struct AlertOptions {
    bool newDxcc = true;
    bool newDxccBand = true;
    bool newGrid = true;
    bool newGridBand = false;
    bool newCall = false;
    bool newCallBand = false;
};

class WorkedIndex {
public:
    void clear();
    // Add one QSO. 'band' like "20m" (may be empty), 'grid' 4+ chars or empty.
    void add(std::string_view call, std::string_view band, std::string_view grid, const CtyDatabase& cty);
    // Add all records of an ADIF file's text; returns the number of QSOs.
    int addAdif(std::string_view text, const CtyDatabase& cty);
    size_t size() const { return qsos_; }

    bool callWorked(std::string_view call, std::string_view band = {}) const;
    bool entityWorked(int entity, std::string_view band = {}) const;
    bool gridWorked(std::string_view grid, std::string_view band = {}) const;

    // Highest enabled alert for hearing 'call' (with 'grid' if the message
    // carried one) on 'band'.
    Alert classify(std::string_view call, std::string_view grid, std::string_view band, const CtyDatabase& cty,
                   const AlertOptions& o) const;

private:
    static std::string key(std::string_view a, std::string_view band);
    std::unordered_set<std::string> calls_, entities_, grids_;   // keys with and without "|band"
    size_t qsos_ = 0;
};

} // namespace ft8
