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

} // namespace

ParsedMessage parseMessage(const std::string& text)
{
    ParsedMessage m;
    auto t = tokens(text);
    if (t.size() < 2)
        return m;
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
    startWith(m.from, grid ? m.extra : "", snr, Step::SendGrid);
    r.changed = true;
    return r;
}

QsoSequencer::Result QsoSequencer::onReceived(const std::string& text, int snr)
{
    Result r;
    const ParsedMessage m = parseMessage(text);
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
        logged_ = false;
    }
    const Step before = step_;
    const std::string& x = m.extra;
    if (x.empty() || isGrid4(x)) {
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
    if (wantsToTransmit() && ++retries_ >= maxRetries_) {
        step_ = Step::Idle;
        r.changed = true;
    }
    return r;
}

std::string QsoSequencer::messageFor(Step s) const
{
    const std::string dx = dxCall_.empty() ? "<DX>" : dxCall_;
    auto fmt = [&](const std::string& a, const std::string& b, const std::string& c) {
        const std::string msg = a + " " + b + (c.empty() ? "" : " " + c);
        if (c.empty())
            return msg;
        if (a == "CQ")   // a CQ cannot be hashed: the call alone, in full
            return packMessage(msg) ? msg : a + " " + b;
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
    switch (s) {
    case Step::CallingCq: return fmt("CQ", myCall_, myGrid_);
    case Step::SendGrid: return fmt(dx, myCall_, myGrid_);
    case Step::SendReport: return fmt(dx, myCall_, formatReport(reportSent_));
    case Step::SendRReport: return fmt(dx, myCall_, "R" + formatReport(reportSent_));
    case Step::SendRR73: return fmt(dx, myCall_, "RR73");
    case Step::Send73: return fmt(dx, myCall_, "73");
    case Step::Idle:
    case Step::Done: break;
    }
    return {};
}

std::string QsoSequencer::currentMessage() const { return messageFor(step_); }

} // namespace ft8
