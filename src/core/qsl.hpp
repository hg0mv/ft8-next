// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - helpers for uploading QSOs to LoTW (via TQSL) and the QRZ.com
// logbook: response parsing and status mapping, kept free of Qt so they can
// be unit tested.
#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

// Marks a user-visible core string for translation (the app translates it
// when it shows it); expands to the string itself.
#define FT8_TR(s) s

namespace ft8 {

// QRZ Logbook API answers "RESULT=OK&LOGIDS=123&COUNT=1": name=value pairs
// joined by '&'. Names are upper-cased; values are URL-decoded.
std::map<std::string, std::string> parseQrzResponse(std::string_view body);

struct UploadOutcome {
    enum Kind {
        Ok,          // accepted
        Duplicate,   // already there: nothing more to do
        Retry,       // temporary (network, server): keep and try later
        Fail,        // permanent: keep aside and tell the user
        Blocked,     // the settings are wrong: keep, tell the user, try later
    } kind = Fail;
    std::string text {};  // short description for the status bar (translation key, see FT8_TR)
    std::string detail {}; // extra detail shown in parentheses, untranslated
};

// Outcome of one QRZ INSERT from its parsed response.
UploadOutcome qrzOutcome(const std::map<std::string, std::string>& r);

// Outcome of a "tqsl -d -u -a compliant -x" run from its exit code.
UploadOutcome tqslOutcome(int exitCode);

// Address of a Wavelog API endpoint from what the user typed; empty for an empty address.
std::string wavelogUrl(std::string_view base, std::string_view endpoint);

// Outcome of one QSO sent to Wavelog: HTTP status (0: no answer), the "status"
// field, "adif_count" (-1: not sent), and the "messages" or "reason" text of the answer.
UploadOutcome wavelogOutcome(int http, std::string_view status, int count, std::string_view message);

// Station location names from TQSL's station_data XML file.
std::vector<std::string> parseStationLocations(std::string_view xml);

} // namespace ft8
