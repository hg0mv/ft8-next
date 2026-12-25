// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - ARRL's list of LoTW users (lotw-user-activity.csv), to mark the
// stations that are likely to confirm a QSO.
#pragma once
#include <string>
#include <string_view>
#include <unordered_map>

namespace ft8 {

class LotwUsers {
public:
    // Replace the list with the "CALL,YYYY-MM-DD,hh:mm:ss" rows of 'csv' whose
    // last upload is on or after 'cutoff' (YYYY-MM-DD). Returns how many.
    int load(std::string_view csv, std::string_view cutoff);
    void clear() { users_.clear(); }
    // Date of the last upload of exactly this call; empty if not listed.
    std::string lastUpload(const std::string& call) const;

private:
    std::unordered_map<std::string, std::string> users_;
};

} // namespace ft8
