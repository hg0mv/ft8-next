// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - ADIF log as an editable document: header and records with
// their fields kept in file order, so a log can be read, changed and
// written back without losing fields this program does not know.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ft8 {

struct AdifField {
    std::string name;    // upper case, e.g. "CALL"
    std::string value;
    std::string type;    // optional data type indicator ("<NAME:len:T>"), usually empty
};

struct AdifQso {
    std::vector<AdifField> fields;

    // Value of a field (case-insensitive name); empty if absent.
    std::string get(std::string_view name) const;
    bool has(std::string_view name) const;
    // Set a field, keeping its place if it exists; an empty value removes it.
    void set(std::string_view name, std::string_view value);
    void erase(std::string_view name);

    // "FT4" for MODE=MFSK SUBMODE=FT4, else SUBMODE or MODE.
    std::string mode() const;
    // FT4 -> MODE=MFSK SUBMODE=FT4; anything else -> MODE=<m>, no SUBMODE.
    void setMode(std::string_view m);
    // Sortable UTC start key "YYYYMMDDHHMMSS" (time padded with zeros).
    std::string startKey() const;
};

struct AdifLog {
    std::string header;   // verbatim, up to and including "<EOH>" and its line end; may be empty
    std::vector<AdifQso> qsos;
};

// Parse a whole ADIF file. Field lengths are counted in bytes (UTF-8).
AdifLog parseAdifLog(std::string_view text);
// One record as written to a file: "<CALL:5>HG0MV <MODE:3>FT8 ... <EOR>".
std::string adifRecordText(const AdifQso& q);
// The whole file; a log without a header gets the FT-8 Next one.
std::string writeAdifLog(const AdifLog& log);
std::string defaultAdifHeader();

} // namespace ft8
