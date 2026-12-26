// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - contest log: Cabrillo 3.0 export from the ADIF log, and the
// stations already worked in the contest (dupes).
#pragma once
#include "adif.hpp"

#include <set>

namespace ft8 {

// One contest weekend in the log: the QSOs of a CONTEST_ID without a break
// longer than kContestGapDays.
constexpr int kContestGapDays = 4;

struct ContestEvent {
    std::string id;                    // ADIF CONTEST_ID
    std::string firstDate, lastDate;   // "YYYYMMDD"
    std::vector<size_t> qsos;          // indices into AdifLog::qsos, by start time
};

// Oldest first.
std::vector<ContestEvent> contestEvents(const AdifLog& log);

// The usual CONTEST: line for an ADIF id (the operator checks it against the rules).
std::string cabrilloContestName(const std::string& adifId);

struct CabrilloHeader {
    std::string contest, call, location, gridLocator, name, club;
    std::string categoryOperator = "SINGLE-OP", categoryPower = "LOW", categoryAssisted = "NON-ASSISTED";
};

// "QSO: ..." line; empty if the record lacks the exchange or the call.
std::string cabrilloQsoLine(const AdifQso& q, const std::string& myCall);

// The whole file. 'skipped' counts the QSOs left out for a missing exchange.
std::string writeCabrillo(const CabrilloHeader& h, const AdifLog& log, const ContestEvent& event, int* skipped = nullptr);

// Key "CALL|band" of every station of this contest worked since kContestGapDays
// before 'today' ("YYYYMMDD").
std::set<std::string> contestWorked(const AdifLog& log, const std::string& contestId, const std::string& today);
std::string dupeKey(const std::string& call, const std::string& band);

} // namespace ft8
