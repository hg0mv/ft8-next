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
    // DXpedition "A RR73; B <FOX> -NN": A is acknowledged here, while B (to),
    // FOX (from) and the report (extra) read like a normal message.
    std::string rr73To;
};

ParsedMessage parseMessage(const std::string& text);

// "KH1/KH7Z" -> "KH7Z": the part a Hound calls the Fox by.
std::string baseCall(const std::string& call);

// The numbers are stored in the settings. NA VHF, WW Digi and ARRL Digi exchange
// the grid; Field Day sends class and section, the FT Roundup RST and state or serial,
// EU VHF report + serial and a six-character grid, with both calls hashed.
enum class Contest { None = 0, NaVhf = 1, WwDigi = 2, ArrlDigi = 3, FieldDay = 4, Roundup = 5, EuVhf = 6 };

// Our own exchange can be sent: Field Day "1D DX"; FT Roundup a state, or
// empty / "DX" for a serial number; EU VHF our six-character grid.
bool validExchange(Contest c, const std::string& exchange);

// ADIF CONTEST_ID of a QSO made in the given month (1..12); empty without a contest.
std::string contestId(Contest c, int month);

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

    // Hound side of the DXpedition (Fox/Hound) mode: we work one Fox.
    void setHound(bool on) { hound_ = on; }
    bool hound() const { return hound_; }

    void setContest(Contest c) { contest_ = c; }
    Contest contest() const { return contest_; }
    void setExchange(const std::string& exchange);
    // Serial of the next QSO (FT Roundup, EU VHF); the one in progress keeps its number.
    void setSerial(int n) { serial_ = n; }
    // What we give in this QSO: "2B EMA", "589 MA", "529 0013", "570123 IO91NP";
    // empty in other contests.
    std::string exchangeSent() const;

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
    Result onFox(const ParsedMessage& m, int snr);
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
    bool hound_ = false;
    Contest contest_ = Contest::None;
    std::string exchange_;
    int serial_ = 1;
    int qsoSerial_ = 1;
    bool ownExchange() const
    {
        return contest_ == Contest::FieldDay || contest_ == Contest::Roundup || contest_ == Contest::EuVhf;
    }
    bool serialExchange() const { return exchange_.empty() || exchange_ == "DX" || exchange_ == "#"; }
};

// Audio frequency of a Hound's next transmission. Calls go out in 1000-2900 Hz
// (kept if already there, else chosen by 'pick'); R+report goes where the Fox
// called, and every other repeat 300 Hz away from it.
int houndTxFreq(QsoSequencer::Step step, int current, int foxFreq, int retries, unsigned pick);

} // namespace ft8
