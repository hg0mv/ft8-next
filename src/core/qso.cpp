// SPDX-License-Identifier: GPL-3.0-or-later
#include "qso.hpp"
#include "message.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>
#include <vector>

namespace ft8 {
namespace {

std::vector<std::string> tokens(const std::string& s)
{
    std::vector<std::string> t;
    std::istringstream is(s);
    std::string w;
    while (is >> w)
        t.push_back(w);
    return t;
}

std::string stripBrackets(std::string c)
{
    if (c.size() > 2 && c.front() == '<' && c.back() == '>')
        c = c.substr(1, c.size() - 2);
    return c;
}

bool isReport(const std::string& s)
{
    return s.size() == 3 && (s[0] == '+' || s[0] == '-') && std::isdigit(static_cast<unsigned char>(s[1])) &&
           std::isdigit(static_cast<unsigned char>(s[2]));
}

// The other station's Field Day ("6A WI") or FT Roundup ("579 WI") exchange,
// without the leading "R ".
bool isExchange(Contest c, const std::string& s)
{
    const auto t = tokens(s);
    if (t.size() != 2)
        return false;
    const std::string& a = t[0];
    if (c == Contest::EuVhf)   // "570123 IO91NP"
        return a.size() == 6 && a.front() == '5' && t[1].size() == 6;
    if (c == Contest::FieldDay)
        return a.size() >= 2 && std::isdigit(static_cast<unsigned char>(a.front())) && a.back() >= 'A' && a.back() <= 'F';
    return c == Contest::Roundup && a.size() == 3 && a.front() == '5' && a.back() == '9';
}

} // namespace

std::string contestId(Contest c, int month)
{
    switch (c) {
    case Contest::WwDigi: return "WW-DIGI";
    case Contest::ArrlDigi: return "ARRL-DIGI";
    case Contest::NaVhf:
        return month == 1 ? "ARRL-VHF-JAN" : month == 6 ? "ARRL-VHF-JUN" : month == 7 ? "CQ-VHF"
             : month == 9 ? "ARRL-VHF-SEP" : "NA-VHF";
    case Contest::FieldDay: return "ARRL-FIELD-DAY";
    case Contest::Roundup: return "FT-ROUNDUP";   // neither is in ADIF's list
    case Contest::EuVhf: return "EU-VHF";
    case Contest::None: break;
    }
    return {};
}

bool validExchange(Contest c, const std::string& exchange)
{
    const std::string x = normaliseMessage(exchange);
    // The message packer holds the section and state tables.
    if (c == Contest::FieldDay) {
        const auto p = packMessage("K1ABC W9XYZ " + x);
        return p && unpackMessage(*p).type == MessageType::FieldDay;
    }
    if (c == Contest::Roundup) {
        if (x.empty() || x == "DX" || x == "#")
            return true;
        const auto p = packMessage("K1ABC W9XYZ 579 " + x);
        return p && unpackMessage(*p).type == MessageType::Roundup;
    }
    if (c == Contest::EuVhf) {
        const auto p = packMessage("<K1ABC> <W9XYZ> 520001 " + x);
        return p && unpackMessage(*p).type == MessageType::EuVhf;
    }
    return true;
}

std::string baseCall(const std::string& call)
{
    const std::string s = stripBrackets(call);
    std::string best;
    size_t from = 0;
    while (from <= s.size()) {
        const size_t to = std::min(s.find('/', from), s.size());
        const std::string part = s.substr(from, to - from);
        if (part.size() > best.size() && std::any_of(part.begin(), part.end(), ::isdigit))
            best = part;
        from = to + 1;
    }
    return best.empty() ? s : best;
}

ParsedMessage parseMessage(const std::string& text)
{
    ParsedMessage m;
    auto t = tokens(text);
    if (!t.empty() && t[0] == "TU;")   // FT Roundup's "thank you" in front of the next exchange
        t.erase(t.begin());
    if (t.size() < 2)
        return m;
    if (t.size() == 5 && t[1] == "RR73;") {
        m.rr73To = stripBrackets(t[0]);
        m.to = stripBrackets(t[2]);
        m.from = stripBrackets(t[3]);
        m.extra = t[4];
        m.valid = !m.from.empty() && m.from != "...";
        return m;
    }
    size_t i = 0;
    if (t[0] == "CQ") {
        m.cq = true;
        i = 1;
        if (t.size() >= 3 && !std::any_of(t[1].begin(), t[1].end(), ::isdigit))
            m.cqModifier = t[i++];
        else if (t.size() >= 3 && t[1].size() == 3 && std::all_of(t[1].begin(), t[1].end(), ::isdigit))
            m.cqModifier = t[i++];
        if (i >= t.size())
            return m;
        m.from = stripBrackets(t[i++]);
    } else {
        m.to = stripBrackets(t[0]);
        m.from = stripBrackets(t[1]);
        i = 2;
    }
    for (; i < t.size(); ++i)
        m.extra += (m.extra.empty() ? "" : " ") + t[i];
    m.valid = !m.from.empty() && m.from != "...";
    return m;
}

std::string QsoSequencer::formatReport(int snr)
{
    snr = std::clamp(snr, -30, 49);
    char buf[8];
    std::snprintf(buf, sizeof buf, "%+03d", snr);
    return buf;
}

void QsoSequencer::setStation(const std::string& myCall, const std::string& myGrid)
{
    myCall_ = normaliseMessage(myCall);
    myGrid_ = normaliseMessage(myGrid).substr(0, 4);
}

void QsoSequencer::setExchange(const std::string& exchange) { exchange_ = normaliseMessage(exchange); }

std::string QsoSequencer::exchangeSent() const
{
    if (contest_ == Contest::FieldDay)
        return exchange_;
    if (contest_ != Contest::Roundup && contest_ != Contest::EuVhf)
        return {};
    const int strength = std::clamp((reportSent_ + 36) / 6, 2, 9);   // as WSJT-X does
    char rst[16], serial[16];
    if (contest_ == Contest::EuVhf) {
        std::snprintf(rst, sizeof rst, "5%d", strength);
        std::snprintf(serial, sizeof serial, "%04d", qsoSerial_);
        return rst + std::string(serial) + " " + exchange_;
    }
    std::snprintf(rst, sizeof rst, "5%d9 ", strength);
    std::snprintf(serial, sizeof serial, "%04d", qsoSerial_);
    return rst + (serialExchange() ? std::string(serial) : exchange_);
}

bool QsoSequencer::isMe(const std::string& call) const
{
    return !myCall_.empty() && stripBrackets(call) == myCall_;
}

void QsoSequencer::go(Step s)
{
    if (s != step_)
        retries_ = 0;
    step_ = s;
}

void QsoSequencer::startWith(const std::string& dx, const std::string& grid, int snr, Step s)
{
    dxCall_ = dx;
    dxGrid_ = grid;
    reportSent_ = snr;
    reportRcvd_.clear();
    qsoSerial_ = serial_;
    logged_ = false;
    retries_ = 0;
    step_ = s;
}

void QsoSequencer::callCq()
{
    dxCall_.clear();
    dxGrid_.clear();
    reportRcvd_.clear();
    logged_ = false;
    retries_ = 0;
    step_ = Step::CallingCq;
}

void QsoSequencer::halt()
{
    step_ = Step::Idle;
    retries_ = 0;
}

void QsoSequencer::reset()
{
    halt();
    dxCall_.clear();
    dxGrid_.clear();
    reportRcvd_.clear();
    logged_ = false;
}

QsoSequencer::Result QsoSequencer::pick(const std::string& text, int snr)
{
    Result r;
    const ParsedMessage m = parseMessage(text);
    if (!m.valid || isMe(m.from))
        return r;
    if (hound_) {
        // Only the Fox: a grid or R-report outside a CQ is another Hound.
        const bool rReport = !m.extra.empty() && m.extra[0] == 'R' && isReport(m.extra.substr(1));
        if (!m.cq && (rReport || (isGrid4(m.extra) && m.extra != "RR73")))
            return r;
        startWith(m.from, "", snr, Step::SendGrid);
        onFox(m, snr);
        r.changed = true;
        return r;
    }
    if (isMe(m.to)) {
        // Somebody calling us: start (or continue) the QSO with them.
        if (m.from != dxCall_ || step_ == Step::Idle || step_ == Step::Done)
            startWith(m.from, "", snr, Step::SendReport);
        r = onReceived(text, snr);
        r.changed = true;
        return r;
    }
    // CQ or a station working someone else: call the sender.
    const bool grid = isGrid4(m.extra);
    startWith(m.from, grid ? m.extra : "", snr,
              contest_ == Contest::FieldDay || contest_ == Contest::Roundup ? Step::SendReport : Step::SendGrid);
    r.changed = true;
    return r;
}

QsoSequencer::Result QsoSequencer::onReceived(const std::string& text, int snr)
{
    Result r;
    const ParsedMessage m = parseMessage(text);
    if (hound_)
        return onFox(m, snr);
    if (!m.rr73To.empty())
        return r;   // a Fox's message: only meaningful to a Hound
    if (!m.valid || m.cq || !isMe(m.to))
        return r;
    if (step_ == Step::Idle)
        return r;   // not in a QSO and not calling: operator decides
    const bool newCaller = dxCall_.empty() && step_ == Step::CallingCq;
    if (!newCaller && m.from != dxCall_)
        return r;   // someone else calling: leave it to the operator
    if (newCaller) {
        dxCall_ = m.from;
        dxGrid_.clear();
        reportRcvd_.clear();
        qsoSerial_ = serial_;
        logged_ = false;
    }
    const Step before = step_;
    const std::string& x = m.extra;
    const bool grids = contest_ != Contest::None && !ownExchange();
    const bool roger = x.rfind("R ", 0) == 0;
    if (ownExchange() && isExchange(contest_, roger ? x.substr(2) : x)) {
        reportRcvd_ = roger ? x.substr(2) : x;
        if (contest_ == Contest::EuVhf)
            dxGrid_ = reportRcvd_.substr(reportRcvd_.size() - 6);
        if (before == Step::CallingCq || before == Step::SendGrid)
            reportSent_ = snr;
        if (roger) {
            go(Step::SendRR73);
            if (!logged_) {
                logged_ = true;
                r.logQso = true;
            }
        } else if (before == Step::CallingCq || before == Step::SendGrid || before == Step::SendReport) {
            go(Step::SendRReport);
        }
    } else if (grids && x.size() == 6 && x.rfind("R ", 0) == 0 && isGrid4(x.substr(2))) {
        dxGrid_ = x.substr(2);
        go(Step::SendRR73);
        if (!logged_) {
            logged_ = true;
            r.logQso = true;
        }
    } else if (grids && (x.empty() || isGrid4(x))) {
        // Contest: their grid is the exchange, ours goes back with an R.
        if (isGrid4(x))
            dxGrid_ = x;
        if (before == Step::CallingCq || before == Step::SendGrid || before == Step::SendReport) {
            reportSent_ = snr;
            go(Step::SendRReport);
        }
    } else if (x.empty() || isGrid4(x)) {
        if (isGrid4(x))
            dxGrid_ = x;
        reportSent_ = snr;
        go(Step::SendReport);
    } else if (isReport(x)) {
        reportRcvd_ = x;
        if (before == Step::CallingCq || before == Step::SendGrid)
            reportSent_ = snr;   // first report we give: how we hear them now
        if (before == Step::CallingCq || before == Step::SendGrid || before == Step::SendReport ||
            before == Step::SendRReport)
            go(Step::SendRReport);
    } else if (x.size() == 4 && x[0] == 'R' && isReport(x.substr(1))) {
        reportRcvd_ = x.substr(1);
        go(Step::SendRR73);
        if (!logged_) {
            logged_ = true;
            r.logQso = true;
        }
    } else if (x == "RRR" || x == "RR73") {
        go(Step::Send73);
        if (!logged_) {
            logged_ = true;
            r.logQso = true;
        }
    } else if (x == "73") {
        if (!logged_ && (before == Step::SendRR73 || before == Step::Send73 || before == Step::Done)) {
            logged_ = true;
            r.logQso = true;
        }
        go(Step::Done);
    }
    r.changed = step_ != before || newCaller;
    return r;
}

QsoSequencer::Result QsoSequencer::onFox(const ParsedMessage& m, int snr)
{
    Result r;
    if (m.cq || step_ == Step::Idle || step_ == Step::Done)
        return r;
    const bool two = !m.rr73To.empty();
    const bool ack = two ? isMe(m.rr73To) : isMe(m.to) && (m.extra == "RR73" || m.extra == "RRR");
    const bool report = isMe(m.to) && isReport(m.extra);
    if (!ack && !report)
        return r;
    // The Fox's call is only a hash in the two-in-one message; unresolved, it is
    // taken to be ours, as we only listen to the Fox we called.
    if (!(two && m.from == "...") && baseCall(m.from) != baseCall(dxCall_))
        return r;
    if (m.from.find('/') != std::string::npos)
        dxCall_ = m.from;
    const Step before = step_;
    if (report) {
        reportRcvd_ = m.extra;
        if (before == Step::SendGrid)
            reportSent_ = snr;
        go(Step::SendRReport);
    } else if (before == Step::SendRReport) {
        go(Step::Done);
        if (!logged_) {
            logged_ = true;
            r.logQso = true;
        }
    }
    r.changed = step_ != before;
    return r;
}

QsoSequencer::Result QsoSequencer::onTransmitted()
{
    Result r;
    if (step_ == Step::Send73 || step_ == Step::SendRR73) {
        // Final courtesy message sent once; keep listening for repeats.
        go(Step::Done);
        r.changed = true;
        return r;
    }
    if (step_ == Step::CallingCq)
        return r;   // CQ repeats until somebody answers or the operator stops
    constexpr int kHoundTransmissions = 4;   // two minutes
    if (wantsToTransmit() && ++retries_ >= (hound_ ? kHoundTransmissions : maxRetries_)) {
        step_ = Step::Idle;
        r.changed = true;
    }
    return r;
}

std::string QsoSequencer::messageFor(Step s) const
{
    const std::string dx = dxCall_.empty() ? "<DX>" : hound_ ? baseCall(dxCall_) : dxCall_;
    auto fmt = [&](const std::string& a, const std::string& b, const std::string& c) {
        const std::string msg = a + " " + b + (c.empty() ? "" : " " + c);
        if (c.empty())
            return msg;
        if (a.rfind("CQ", 0) == 0)   // a CQ cannot be hashed: the call alone, in full
            return packMessage(msg) ? msg : "CQ " + b;
        // A non-standard callsign (HA/G4RCR) fits next to a grid or report only
        // as a hash, in brackets. The other call then goes out in full.
        const std::string tail = " " + c;
        if (!isStandardCallsign(a)) {
            const std::string hashed = "<" + a + "> " + b + tail;
            if (packMessage(hashed))
                return hashed;
        }
        if (!isStandardCallsign(b)) {
            const std::string hashed = a + " <" + b + ">" + tail;
            if (packMessage(hashed))
                return hashed;
        }
        // Two non-standard calls: the short i3=4 form without grid or report.
        return packMessage(msg) ? msg : a + " " + b;
    };
    // EU VHF exchanges carry both calls as hashes.
    if (contest_ == Contest::EuVhf && !isReport(reportRcvd_) && (s == Step::SendReport || s == Step::SendRReport))
        return "<" + dx + "> <" + myCall_ + (s == Step::SendRReport ? "> R " : "> ") + exchangeSent();
    switch (s) {
    case Step::CallingCq:
        return fmt(contest_ == Contest::None ? "CQ" : contest_ == Contest::WwDigi ? "CQ WW"
                   : contest_ == Contest::FieldDay ? "CQ FD" : contest_ == Contest::Roundup ? "CQ RU" : "CQ TEST",
                   myCall_, myGrid_);
    case Step::SendGrid: return fmt(dx, myCall_, myGrid_);
    case Step::SendReport: return fmt(dx, myCall_, ownExchange() ? exchangeSent() : formatReport(reportSent_));
    case Step::SendRReport:
        // In a contest R + our exchange, unless they sent a dB report.
        if (contest_ == Contest::None || isReport(reportRcvd_))
            return fmt(dx, myCall_, "R" + formatReport(reportSent_));
        return fmt(dx, myCall_, "R " + (ownExchange() ? exchangeSent() : myGrid_));
    case Step::SendRR73: return fmt(dx, myCall_, "RR73");
    case Step::Send73: return fmt(dx, myCall_, "73");
    case Step::Idle:
    case Step::Done: break;
    }
    return {};
}

std::string QsoSequencer::currentMessage() const { return messageFor(step_); }

int houndTxFreq(QsoSequencer::Step step, int current, int foxFreq, int retries, unsigned pick)
{
    constexpr int kLow = 1000, kHigh = 2900, kShift = 300;
    if (step == QsoSequencer::Step::SendRReport && foxFreq > 0) {
        if (retries % 2 == 0)
            return foxFreq;
        return foxFreq < 600 ? foxFreq + kShift : foxFreq - kShift;
    }
    if (current >= kLow && current <= kHigh)
        return current;
    return kLow + static_cast<int>(pick % (kHigh - kLow + 1));
}

} // namespace ft8
