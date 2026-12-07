// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - automatic QSO sequencing for standard FT8 exchanges.
#pragma once
#include <optional>
#include <string>

namespace ft8 {

// A received message split into its addressing parts.
struct ParsedMessage {
    bool cq = false;          // "CQ [mod] CALL [GRID]"
    std::string cqModifier;   // "DX", "POTA", ...
    std::string to;           // first call (empty for CQ)
    std::string from;         // second call
    std::string extra;        // grid, report, R-report, RRR, RR73, 73 or empty
    bool valid = false;
};

ParsedMessage parseMessage(const std::string& text);

class QsoSequencer {
public:
    enum class Step {
        Idle,          // not transmitting
        CallingCq,     // Tx6: CQ MYCALL GRID
        SendGrid,      // Tx1: DX MYCALL GRID
        SendReport,    // Tx2: DX MYCALL -NN
        SendRReport,   // Tx3: DX MYCALL R-NN
        SendRR73,      // Tx4: DX MYCALL RR73
        Send73,        // Tx5: DX MYCALL 73
        Done,          // QSO complete, listening only
    };

    struct Result {
        bool changed = false;     // step or DX changed
        bool logQso = false;      // QSO is complete enough to log now
    };

    void setStation(const std::string& myCall, const std::string& myGrid);
    const std::string& myCall() const { return myCall_; }

    // Operator actions
    void callCq();
    // Operator picked a decoded line (double-click). snr = how we heard it.
    Result pick(const std::string& text, int snr);
    void halt();
    void reset();

    // Every decode of a finished receive slot is offered here.
    Result onReceived(const std::string& text, int snr);
    // Called after a transmission of the current message was completed.
    Result onTransmitted();

    Step step() const { return step_; }
    std::string currentMessage() const;
    std::string messageFor(Step s) const;
    bool wantsToTransmit() const { return step_ != Step::Idle && step_ != Step::Done; }

    const std::string& dxCall() const { return dxCall_; }
    const std::string& dxGrid() const { return dxGrid_; }
    int reportSent() const { return reportSent_; }
    const std::string& reportReceived() const { return reportRcvd_; }
    int retries() const { return retries_; }
    void setMaxRetries(int n) { maxRetries_ = n; }
    bool logged() const { return logged_; }

    static std::string formatReport(int snr);

private:
    void startWith(const std::string& dx, const std::string& grid, int snr, Step s);
    void go(Step s);
    bool isMe(const std::string& call) const;

    std::string myCall_, myGrid_;
    std::string dxCall_, dxGrid_, reportRcvd_;
    int reportSent_ = -10;
    Step step_ = Step::Idle;
    int retries_ = 0;
    int maxRetries_ = 6;
    bool logged_ = false;
};

} // namespace ft8
