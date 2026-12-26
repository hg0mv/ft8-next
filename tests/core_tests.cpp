// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next core unit tests (no external framework).
#include "core/decoder.hpp"
#include "core/ft4.hpp"
#include "core/ft4decoder.hpp"
#include "core/ldpc.hpp"
#include "core/message.hpp"
#include "core/qso.hpp"
#include "core/synth.hpp"
#include "core/txlevel.hpp"
#include "core/freqplan.hpp"
#include "core/pskreporter.hpp"
#include "core/usbtopo.hpp"
#include "core/geo.hpp"
#include "core/timesync.hpp"
#include "core/cty.hpp"
#include "core/worked.hpp"
#include "core/adif.hpp"
#include "core/cabrillo.hpp"
#include "core/http.hpp"
#include "core/spectrum.hpp"
#include "core/qsl.hpp"
#include "core/wav.hpp"
#include "core/bandwatch.hpp"
#include "core/lotwusers.hpp"

#include <fstream>
#include <set>
#include <sstream>

#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace ft8;

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

static void roundTrip(const std::string& in, const std::string& expect, MessageType type)
{
    CallsignHashTable ht;
    auto p = packMessage(in, &ht);
    CHECK(p.has_value());
    if (!p)
        return;
    auto d = unpackMessage(*p, &ht);
    if (d.text != expect || d.type != type) {
        std::fprintf(stderr, "FAIL round trip '%s' -> '%s' (type %d), expected '%s'\n", in.c_str(), d.text.c_str(),
                     static_cast<int>(d.type), expect.c_str());
        ++failures;
    }
}

static void testMessages()
{
    roundTrip("CQ K1ABC FN42", "CQ K1ABC FN42", MessageType::Standard);
    roundTrip("cq  ha5xyz  jn97", "CQ HA5XYZ JN97", MessageType::Standard);
    roundTrip("K1ABC W9XYZ EN37", "K1ABC W9XYZ EN37", MessageType::Standard);
    roundTrip("W9XYZ K1ABC -11", "W9XYZ K1ABC -11", MessageType::Standard);
    roundTrip("K1ABC W9XYZ R-09", "K1ABC W9XYZ R-09", MessageType::Standard);
    roundTrip("K1ABC W9XYZ +05", "K1ABC W9XYZ +05", MessageType::Standard);
    roundTrip("W9XYZ K1ABC RRR", "W9XYZ K1ABC RRR", MessageType::Standard);
    roundTrip("K1ABC W9XYZ RR73", "K1ABC W9XYZ RR73", MessageType::Standard);
    roundTrip("W9XYZ K1ABC 73", "W9XYZ K1ABC 73", MessageType::Standard);
    roundTrip("K1ABC W9XYZ R FN42", "K1ABC W9XYZ R FN42", MessageType::Standard);
    roundTrip("CQ DX HA1AB JN86", "CQ DX HA1AB JN86", MessageType::Standard);
    roundTrip("CQ POTA HA1AB JN86", "CQ POTA HA1AB JN86", MessageType::Standard);
    roundTrip("CQ 290 HA1AB JN86", "CQ 290 HA1AB JN86", MessageType::Standard);
    roundTrip("K1ABC/R W9XYZ EN37", "K1ABC/R W9XYZ EN37", MessageType::Standard);
    roundTrip("HA1AB/P K1ABC JN86", "HA1AB/P K1ABC JN86", MessageType::Standard);
    roundTrip("CQ 3DA0XYZ KG53", "CQ 3DA0XYZ KG53", MessageType::Standard);
    roundTrip("CQ 3XY1Z IJ39", "CQ 3XY1Z IJ39", MessageType::Standard);
    roundTrip("K1ABC G4A", "K1ABC G4A", MessageType::Standard);
    roundTrip("CQ HA/K1ABC", "CQ HA/K1ABC", MessageType::NonStandard);
    roundTrip("HA/K1ABC W9XYZ RR73", "HA/K1ABC <W9XYZ> RR73", MessageType::NonStandard);
    roundTrip("W9XYZ HA/K1ABC", "<W9XYZ> HA/K1ABC", MessageType::NonStandard);
    roundTrip("<HA/K1ABC> W9XYZ -10", "<HA/K1ABC> W9XYZ -10", MessageType::Standard);
    roundTrip("TNX BOB 73 GL", "TNX BOB 73 GL", MessageType::FreeText);
    roundTrip("HELLO WORLD", "HELLO WORLD", MessageType::FreeText);
    roundTrip("123456789ABCDEF012", "123456789ABCDEF012", MessageType::Telemetry);
    CHECK(!packMessage("THIS FREE TEXT IS TOO LONG").has_value());

    // Unknown hashes render as <...>
    auto p = packMessage("<PJ4/K1ABC> W9XYZ RR73");
    CHECK(p.has_value());
    if (p)
        CHECK(unpackMessage(*p).text == "<...> W9XYZ RR73");
}

static void testCodec()
{
    // Every encoded codeword must satisfy all 83 sparse parity checks: this
    // ties the generator and the parity-check tables together.
    std::mt19937 rng(1);
    for (int n = 0; n < 200; ++n) {
        Payload p{};
        for (auto& b : p)
            b = rng() & 1;
        const auto cw = encodeCodeword(p);
        CHECK(parityErrors(cw) == 0);
        CHECK(crcMatches(cw));
    }
    // Tones: Costas arrays at 0, 36, 72.
    auto t = payloadToTones(*packMessage("CQ K1ABC FN42"));
    for (int i = 0; i < 7; ++i) {
        CHECK(t[i] == kCostas[i]);
        CHECK(t[36 + i] == kCostas[i]);
        CHECK(t[72 + i] == kCostas[i]);
    }
}

static void testLdpcNoisy()
{
    std::mt19937 rng(2);
    std::normal_distribution<float> noise(0.0f, 1.0f);
    int ok = 0;
    for (int n = 0; n < 50; ++n) {
        Payload p{};
        for (auto& b : p)
            b = rng() & 1;
        const auto cw = encodeCodeword(p);
        Llr llr;
        const float sigma = 0.7f;   // Eb/N0 about 2.9 dB
        for (int i = 0; i < 174; ++i) {
            const float y = (cw[i] ? -1.0f : 1.0f) + sigma * noise(rng);
            llr[i] = 2.0f * y / (sigma * sigma);
        }
        const auto r = ldpcDecode(llr);
        ok += r.ok && r.bits == cw;
    }
    std::printf("LDPC at sigma 0.7: %d/50\n", ok);
    CHECK(ok >= 45);
}

static void testDecodeSynthetic()
{
    std::mt19937 rng(3);
    std::vector<float> slot(kSlotSamples, 0.0f);
    const std::vector<std::pair<std::string, double>> msgs = {
        {"CQ HA5XYZ JN97", 1000.0}, {"K1ABC W9XYZ -12", 1530.0}, {"W9XYZ K1ABC R-08", 1555.0}, {"CQ DX DL1ABC JO62", 2200.0}};
    for (const auto& [text, f] : msgs) {
        auto w = synthesize(payloadToTones(*packMessage(text)), f);
        for (size_t i = 0; i < w.size(); ++i)
            slot[6000 + i] += 0.05f * w[i];
    }
    std::normal_distribution<float> noise(0.0f, 0.05f);
    for (auto& v : slot)
        v += noise(rng);
    Decoder dec;
    const auto res = dec.decode(slot.data(), static_cast<int>(slot.size()));
    for (const auto& [text, f] : msgs) {
        bool found = false;
        for (const auto& d : res)
            if (d.text == text && std::fabs(d.freq - f) < 2.0 && std::fabs(d.dt) < 0.05)
                found = true;
        if (!found) {
            std::fprintf(stderr, "FAIL decode missing: %s\n", text.c_str());
            ++failures;
        }
    }
    CHECK(res.size() == msgs.size());
}

// Stations whose clock runs ahead start before the slot: the part we did not
// record is lost, but the rest must still decode (WSJT-X reaches dt -2.5).
static void testDecodeEarlySignal()
{
    const std::string msg = "CQ HA5XYZ JN97";
    const auto wave = synthesize(payloadToTones(*packMessage(msg)), 1500.0);
    Decoder dec;
    for (const double dt : {-1.2, -1.5, -2.0, -2.4}) {
        std::mt19937 rng(11);
        std::normal_distribution<float> noise(0.0f, 0.05f);
        std::vector<float> slot(kSlotSamples);
        for (auto& v : slot)
            v = noise(rng);
        const int start = static_cast<int>(std::lround((kTxStartOffset + dt) * kSampleRate));
        for (int i = std::max(0, -start); i < static_cast<int>(wave.size()); ++i)
            slot[start + i] += 0.05f * wave[i];
        const auto res = dec.decode(slot.data(), static_cast<int>(slot.size()));
        const bool ok = res.size() == 1 && res[0].text == msg && std::fabs(res[0].dt - dt) < 0.05;
        if (!ok) {
            std::fprintf(stderr, "FAIL early signal at dt %.1f (%zu decodes)\n", dt, res.size());
            ++failures;
        }
    }
}

// A DX with a non-standard call (HA/G4RCR) must still get reports: the message
// carries its hash in brackets (seen on air: we kept sending no report).
static void testQsoNonStandardCall()
{
    using S = QsoSequencer::Step;
    QsoSequencer q;
    q.setStation("HG0MV", "KN07");
    q.callCq();
    q.onReceived("<HG0MV> HA/G4RCR", 0);
    CHECK(q.step() == S::SendReport && q.dxCall() == "HA/G4RCR");
    CHECK(q.currentMessage() == "<HA/G4RCR> HG0MV +00");
    q.onReceived("HG0MV <HA/G4RCR> -02", 0);
    CHECK(q.currentMessage() == "<HA/G4RCR> HG0MV R+00");
    CHECK(q.messageFor(S::SendGrid) == "<HA/G4RCR> HG0MV KN07");
    CHECK(q.messageFor(S::SendRR73) == "<HA/G4RCR> HG0MV RR73");
    CHECK(q.messageFor(S::Send73) == "<HA/G4RCR> HG0MV 73");

    // Our own call is the non-standard one: it is the one that gets hashed.
    QsoSequencer mine;
    mine.setStation("HA/G4RCR", "KN07");
    mine.pick("CQ HG0MV KN07", -2);
    CHECK(mine.messageFor(S::SendReport) == "HG0MV <HA/G4RCR> -02");

    // Portable /P calls are standard messages: nothing is hashed.
    QsoSequencer p;
    p.setStation("HG0MV", "KN07");
    p.pick("CQ W9XYZ/P EN37", -5);
    CHECK(p.messageFor(S::SendReport) == "W9XYZ/P HG0MV -05");

    // Every one of these must survive the trip over the air.
    for (const char* m : {"<HA/G4RCR> HG0MV +00", "<HA/G4RCR> HG0MV R+00", "<HA/G4RCR> HG0MV RR73",
                          "HG0MV <HA/G4RCR> -02"}) {
        CallsignHashTable ht;
        ht.add("HA/G4RCR");
        const auto packed = packMessage(m);
        CHECK(packed && unpackMessage(*packed, &ht).text == m);
    }
}

// A signal that fades out for 20 symbols in the middle (deep QSB, or a strong
// neighbour keying): the parity bits must carry it through.
static void testDecodeFading()
{
    const std::string msg = "CQ HA5XYZ JN97";
    const auto wave = synthesize(payloadToTones(*packMessage(msg)), 1500.0);
    const double sigma = 0.05;
    const double amp = std::sqrt(2.0 * sigma * sigma * 2500.0 / 6000.0 * std::pow(10.0, -17.0 / 10.0));
    DecoderOptions opt;
    opt.apEnabled = false;
    Decoder dec(opt);
    int ok = 0;
    for (int t = 0; t < 40; ++t) {
        std::mt19937 rng(500 + t);
        std::normal_distribution<float> noise(0.0f, static_cast<float>(sigma));
        std::vector<float> slot(kSlotSamples);
        for (auto& v : slot)
            v = noise(rng);
        for (int i = 0; i < static_cast<int>(wave.size()); ++i)
            if (i < 20 * kSymbolSamples || i >= 40 * kSymbolSamples)
                slot[6000 + i] += static_cast<float>(amp * wave[i]);
        for (const auto& d : dec.decode(slot.data(), static_cast<int>(slot.size())))
            ok += d.text == msg;
    }
    std::printf("faded signal at -17 dB: %d/40\n", ok);
    CHECK(ok >= 33);   // 27 without the relative metric and the extra OSD tries
}

// Weak signals just below the decoding threshold, without a priori knowledge.
static void testDecodeWeak()
{
    const std::string msg = "CQ HA5XYZ JN97";
    const auto wave = synthesize(payloadToTones(*packMessage(msg)), 1500.0);
    const double sigma = 0.05;
    const double amp = std::sqrt(2.0 * sigma * sigma * 2500.0 / 6000.0 * std::pow(10.0, -21.0 / 10.0));
    DecoderOptions opt;
    opt.apEnabled = false;
    Decoder dec(opt);
    int ok = 0;
    for (int t = 0; t < 100; ++t) {
        std::mt19937 rng(900 + t);
        std::normal_distribution<float> noise(0.0f, static_cast<float>(sigma));
        std::vector<float> slot(kSlotSamples);
        for (auto& v : slot)
            v = noise(rng);
        for (size_t i = 0; i < wave.size(); ++i)
            slot[6000 + i] += static_cast<float>(amp * wave[i]);
        for (const auto& d : dec.decode(slot.data(), static_cast<int>(slot.size())))
            ok += d.text == msg;
    }
    std::printf("weak signal at -21 dB: %d/100\n", ok);
    CHECK(ok >= 37);   // 35 with OSD on the received bits alone
}

// Fox/Hound, the Hound side.
static void testHound()
{
    using S = QsoSequencer::Step;
    // The Fox's two-in-one message is not from a station called "RR73;".
    const auto two = parseMessage("K1ABC RR73; W9XYZ <KH1/KH7Z> -08");
    CHECK(two.valid && two.from == "KH1/KH7Z" && two.to == "W9XYZ" && two.extra == "-08" && two.rr73To == "K1ABC");
    CHECK(!parseMessage("K1ABC RR73; W9XYZ <...> -08").from.compare("..."));

    QsoSequencer q;
    q.setStation("HA5XYZ", "JN97");
    q.setHound(true);
    // Another Hound calling is not a Fox.
    CHECK(!q.pick("KH7Z W9XYZ EN37", -5).changed);
    CHECK(q.pick("CQ KH1/KH7Z", -12).changed);
    CHECK(q.step() == S::SendGrid);
    CHECK(q.currentMessage() == "KH7Z HA5XYZ JN97");   // the Fox's base call
    // Somebody else's report changes nothing.
    q.onReceived("K1ABC KH7Z -13", -12);
    CHECK(q.step() == S::SendGrid);
    // Our report, in the second half of the two-in-one message.
    CHECK(!q.onReceived("K1ABC RR73; HA5XYZ <KH1/KH7Z> -08", -14).logQso);
    CHECK(q.step() == S::SendRReport);
    CHECK(q.currentMessage() == "KH7Z HA5XYZ R-14");
    CHECK(q.reportReceived() == "-08");
    // Our acknowledgement, in the first half: log, and no 73.
    CHECK(q.onReceived("HA5XYZ RR73; G4AAA <KH1/KH7Z> -09", -14).logQso);
    CHECK(q.step() == S::Done && !q.wantsToTransmit());
    CHECK(q.dxCall() == "KH1/KH7Z");

    // The plain form of the report and of RR73.
    q.pick("CQ KH7Z", -10);
    q.onReceived("HA5XYZ KH7Z -03", -10);
    CHECK(q.step() == S::SendRReport);
    CHECK(q.onReceived("HA5XYZ KH7Z RR73", -10).logQso);
    CHECK(q.step() == S::Done);

    // Another Fox's two-in-one message is not ours.
    q.pick("CQ KH7Z", -10);
    q.onReceived("K1ABC RR73; HA5XYZ <VP8PJ> -08", -10);
    CHECK(q.step() == S::SendGrid);
    // No answer: stop after four transmissions, whatever the retry setting.
    q.setMaxRetries(20);
    for (int i = 0; i < 3; ++i)
        q.onTransmitted();
    CHECK(q.wantsToTransmit());
    q.onTransmitted();
    CHECK(q.step() == S::Idle);

    // Calling above 1000 Hz; R+report where the Fox called, then 300 Hz away.
    CHECK(houndTxFreq(S::SendGrid, 1500, 0, 0, 7) == 1500);
    CHECK(houndTxFreq(S::SendGrid, 420, 0, 0, 0) == 1000);
    CHECK(houndTxFreq(S::SendGrid, 3500, 0, 0, 1900) == 2900);
    CHECK(houndTxFreq(S::SendRReport, 1500, 420, 0, 0) == 420);
    CHECK(houndTxFreq(S::SendRReport, 420, 420, 1, 0) == 720);
    CHECK(houndTxFreq(S::SendRReport, 720, 420, 2, 0) == 420);
    CHECK(houndTxFreq(S::SendRReport, 800, 800, 1, 0) == 500);
}

// Contest messages, bit for bit as WSJT-X's ft8code packs them.
static void testContestMessages()
{
    const std::pair<const char*, const char*> cases[] = {
        {"K1ABC W9XYZ 6A WI",
         "00001001101111011110001101010000110000101001001110111000001010001001100011000"},
        {"W9XYZ K1ABC R 17B EMA",
         "00001100001010010011101110000000100110111101111000110101100000010001011100000"},
        {"K1ABC W9XYZ 32F DX",
         "00001001101111011110001101010000110000101001001110111000011111011010100100000"},
        {"K1ABC W9XYZ 1A PE",
         "00001001101111011110001101010000110000101001001110111000000000001010101011000"},
        {"K1ABC W9XYZ 579 WI",
         "00000100110111101111000110101000011000010100100111011100001011111101110001011"},
        {"W9XYZ K1ABC R 589 MA",
         "00000110000101001001110111000000010011011110111100011010111101111101010101011"},
        {"TU; K1ABC W9XYZ R 579 0013",
         "10000100110111101111000110101000011000010100100111011100011010000000001101011"},
        {"K1ABC W9XYZ 529 7999",
         "00000100110111101111000110101000011000010100100111011100000001111100111111011"},
        {"HA5XYZ G4ABC 599 DR",
         "01000000110010111111100001000000010010000110000010110011001111111110000010011"},
        {"<PA3XYZ> <G4ABC> R 570123 IO91NP",
         "11001000101100101010110110010100111101000011110110100010111010110000000111101"},
        {"<PA9XYZ> <G4ABC/P> 520001 AA00AA",
         "10000111101111001000101111100100110000000000000010000000000000000000000000101"},
        {"<G4ABC> <PA9XYZ> R 592047 RR99XX",
         "00101010110110000111101100010111111111111111111111000111001100001111111111101"},
    };
    for (const auto& [text, bits] : cases) {
        CallsignHashTable ht;
        // Only the calls in the message: PA3XYZ and G4ABC/P share a 12-bit hash.
        for (const std::string c : {"PA3XYZ", "G4ABC", "PA9XYZ", "G4ABC/P"})
            if (std::string(text).find("<" + c + ">") != std::string::npos)
                ht.add(c);
        const auto p = packMessage(text, &ht);
        CHECK(p.has_value());
        if (!p)
            continue;
        std::string got;
        for (int i = 0; i < 77; ++i)
            got += (*p)[i] ? '1' : '0';
        CHECK(got == bits);
        CHECK(unpackMessage(*p, &ht).text == text);
    }
    // Out-of-range fields are not messages (noise that slips past the CRC).
    for (const char* bits : {
             // Field Day section 127 and class 7, RTTY exchange 8191, EU VHF bad grid
             "00001001101111011110001101010000110000101001001110111000000000001111111011000",
             "00001001101111011110001101010000110000101001001110111000000001110000001011000",
             "00000100110111101111000110101000011000010100100111011100000001111111111111011",
             "10000111101100101010110110010100110000000000000011111111111111111111111111101"}) {
        Payload p{};
        for (int i = 0; bits[i] && i < 77; ++i)
            p[i] = bits[i] == '1';
        CHECK(unpackMessage(p).type == MessageType::Unsupported);
    }
    const auto tu = parseMessage("TU; K1ABC W9XYZ R 579 0013");
    CHECK(tu.valid && tu.to == "K1ABC" && tu.from == "W9XYZ" && tu.extra == "R 579 0013");
}

// Grid-exchange contests (NA VHF, WW Digi, ARRL Digi).
static void testQsoGridContest()
{
    using S = QsoSequencer::Step;
    QsoSequencer run;   // the one calling CQ
    run.setStation("K1ABC", "FN42");
    run.setContest(Contest::WwDigi);
    run.callCq();
    CHECK(run.currentMessage() == "CQ WW K1ABC FN42");
    QsoSequencer sp;   // the one answering
    sp.setStation("W9XYZ", "EN37");
    sp.setContest(Contest::WwDigi);
    CHECK(sp.pick(run.currentMessage(), -7).changed);
    CHECK(sp.currentMessage() == "K1ABC W9XYZ EN37");
    CHECK(!run.onReceived(sp.currentMessage(), -12).logQso);
    CHECK(run.currentMessage() == "W9XYZ K1ABC R FN42" && run.dxGrid() == "EN37");
    CHECK(sp.onReceived(run.currentMessage(), -7).logQso);
    CHECK(sp.currentMessage() == "K1ABC W9XYZ RR73" && sp.dxGrid() == "FN42");
    CHECK(run.onReceived(sp.currentMessage(), -12).logQso);
    CHECK(run.currentMessage() == "W9XYZ K1ABC 73");
    // Every message can be sent as it is.
    for (const char* m : {"CQ WW K1ABC FN42", "W9XYZ K1ABC R FN42", "CQ TEST K1ABC/R FN42", "K1ABC/R W9XYZ EN37"})
        CHECK(unpackMessage(*packMessage(m)).text == m);

    run.setContest(Contest::NaVhf);
    run.callCq();
    CHECK(run.currentMessage() == "CQ TEST K1ABC FN42");
    // A station not in the contest sends a report: answer it with one.
    run.onReceived("K1ABC W9XYZ -10", -12);
    CHECK(run.currentMessage() == "W9XYZ K1ABC R-12");
    // Picking somebody's grid addressed to us starts at R + grid.
    run.pick("K1ABC G4ABC IO91", -3);
    CHECK(run.currentMessage() == "G4ABC K1ABC R FN42" && run.step() == S::SendRReport);
    // Without a contest the grid gets a report, as before.
    run.setContest(Contest::None);
    run.callCq();
    CHECK(run.currentMessage() == "CQ K1ABC FN42");
    run.onReceived("K1ABC W9XYZ EN37", -12);
    CHECK(run.currentMessage() == "W9XYZ K1ABC -12");

    CHECK(contestId(Contest::WwDigi, 8) == "WW-DIGI");
    CHECK(contestId(Contest::ArrlDigi, 6) == "ARRL-DIGI");
    CHECK(contestId(Contest::NaVhf, 6) == "ARRL-VHF-JUN");
    CHECK(contestId(Contest::NaVhf, 7) == "CQ-VHF");
    CHECK(contestId(Contest::NaVhf, 3) == "NA-VHF");
    CHECK(contestId(Contest::None, 6).empty());
}

// ARRL Field Day and FT Roundup: each side sends its own exchange.
static void testQsoExchangeContest()
{
    QsoSequencer run, sp;
    run.setStation("K1ABC", "FN42");
    run.setContest(Contest::FieldDay);
    run.setExchange("2B EMA");
    sp.setStation("W9XYZ", "EN37");
    sp.setContest(Contest::FieldDay);
    sp.setExchange("6a wi");
    run.callCq();
    CHECK(run.currentMessage() == "CQ FD K1ABC FN42");
    CHECK(sp.pick(run.currentMessage(), -7).changed);
    CHECK(sp.currentMessage() == "K1ABC W9XYZ 6A WI" && sp.dxGrid() == "FN42");
    CHECK(!run.onReceived(sp.currentMessage(), -12).logQso);
    CHECK(run.currentMessage() == "W9XYZ K1ABC R 2B EMA" && run.reportReceived() == "6A WI");
    CHECK(sp.onReceived(run.currentMessage(), -7).logQso);
    CHECK(sp.currentMessage() == "K1ABC W9XYZ RR73" && sp.reportReceived() == "2B EMA");
    CHECK(run.onReceived(sp.currentMessage(), -12).logQso);
    CHECK(run.exchangeSent() == "2B EMA" && sp.exchangeSent() == "6A WI");
    // A grid in answer to our CQ: we give the exchange first.
    run.callCq();
    run.onReceived("K1ABC G4ABC IO91", -3);
    CHECK(run.currentMessage() == "G4ABC K1ABC 2B EMA");

    // FT Roundup: RST from how we hear them, then the state or our serial number.
    run.setContest(Contest::Roundup);
    run.setExchange("MA");
    sp.setContest(Contest::Roundup);
    sp.setExchange("");
    sp.setSerial(13);
    run.callCq();
    sp.reset();
    CHECK(run.currentMessage() == "CQ RU K1ABC FN42");
    sp.pick(run.currentMessage(), -20);
    CHECK(sp.currentMessage() == "K1ABC W9XYZ 529 0013");
    sp.setSerial(14);   // the number of a QSO stays, even once it is logged
    CHECK(sp.currentMessage() == "K1ABC W9XYZ 529 0013");
    run.onReceived(sp.currentMessage(), 12);
    CHECK(run.currentMessage() == "W9XYZ K1ABC R 589 MA" && run.reportReceived() == "529 0013");
    CHECK(sp.onReceived(run.currentMessage(), -7).logQso);
    CHECK(sp.reportReceived() == "589 MA" && sp.currentMessage() == "K1ABC W9XYZ RR73");
    CHECK(run.onReceived(sp.currentMessage(), 12).logQso);
    sp.pick("CQ RU K1ABC FN42", 30);
    CHECK(sp.currentMessage() == "K1ABC W9XYZ 599 0014");
    // A station outside the contest sends a dB report: answer it with one.
    run.callCq();
    run.onReceived("K1ABC G4ABC -10", -12);
    CHECK(run.currentMessage() == "G4ABC K1ABC R-12");
    // Every message can be sent as it is.
    for (const char* m : {"CQ FD K1ABC FN42", "CQ RU K1ABC FN42", "K1ABC W9XYZ 6A WI", "K1ABC W9XYZ 529 0013"})
        CHECK(unpackMessage(*packMessage(m)).text == m);

    CHECK(validExchange(Contest::FieldDay, "1D DX"));
    CHECK(validExchange(Contest::FieldDay, "32f ema"));
    CHECK(!validExchange(Contest::FieldDay, ""));
    CHECK(!validExchange(Contest::FieldDay, "1G DX"));
    CHECK(!validExchange(Contest::FieldDay, "1D XX"));
    CHECK(validExchange(Contest::Roundup, ""));
    CHECK(validExchange(Contest::Roundup, "DX"));
    CHECK(validExchange(Contest::Roundup, "ma"));
    CHECK(!validExchange(Contest::Roundup, "XYZ"));
    CHECK(contestId(Contest::FieldDay, 6) == "ARRL-FIELD-DAY");
    CHECK(contestId(Contest::Roundup, 12) == "FT-ROUNDUP");
}

// EU VHF: grid as usual, then report+serial and six-character grid, calls as hashes.
static void testQsoEuVhf()
{
    QsoSequencer run, sp;
    run.setStation("G4ABC", "IO91np");
    run.setContest(Contest::EuVhf);
    run.setExchange("IO91np");
    run.setSerial(123);
    sp.setStation("PA9XYZ", "JO22db");
    sp.setContest(Contest::EuVhf);
    sp.setExchange("JO22DB");
    sp.setSerial(71);
    CallsignHashTable ht;
    // What goes on the air must come back: pack, unpack, hand it over.
    auto air = [&](const QsoSequencer& q) {
        const auto p = packMessage(q.currentMessage(), &ht);
        CHECK(p.has_value());
        const std::string text = p ? unpackMessage(*p, &ht).text : std::string();
        CHECK(text == q.currentMessage());
        return text;
    };
    run.callCq();
    CHECK(run.currentMessage() == "CQ TEST G4ABC IO91");
    sp.pick(air(run), -10);
    CHECK(sp.currentMessage() == "G4ABC PA9XYZ JO22");
    CHECK(!run.onReceived(air(sp), -13).logQso);
    CHECK(run.currentMessage() == "<PA9XYZ> <G4ABC> 530123 IO91NP");
    CHECK(!sp.onReceived(air(run), -10).logQso);
    CHECK(sp.currentMessage() == "<G4ABC> <PA9XYZ> R 540071 JO22DB" && sp.dxGrid() == "IO91NP");
    CHECK(run.onReceived(air(sp), -13).logQso);
    CHECK(run.currentMessage() == "PA9XYZ G4ABC RR73" && run.dxGrid() == "JO22DB");
    CHECK(run.reportReceived() == "540071 JO22DB" && run.exchangeSent() == "530123 IO91NP");
    CHECK(sp.onReceived(air(run), -10).logQso);
    CHECK(sp.currentMessage() == "G4ABC PA9XYZ 73" && sp.reportReceived() == "530123 IO91NP");

    CHECK(validExchange(Contest::EuVhf, "jn97ab"));
    CHECK(!validExchange(Contest::EuVhf, "JN97"));
    CHECK(!validExchange(Contest::EuVhf, ""));
    CHECK(contestId(Contest::EuVhf, 6) == "EU-VHF");
}

// Cabrillo export and dupes from the ADIF log.
static void testCabrillo()
{
    auto qso = [](const char* id, const char* date, const char* call, const char* extra) {
        const std::string text = std::string("<CALL:") + std::to_string(std::strlen(call)) + ">" + call +
                                 " <QSO_DATE:8>" + date + " <TIME_ON:6>181530 <BAND:3>20m <FREQ:9>14.075500 " +
                                 "<STATION_CALLSIGN:6>HA5XYZ <MY_GRIDSQUARE:6>JN97ab <CONTEST_ID:" +
                                 std::to_string(std::strlen(id)) + ">" + id + " " + extra + "<EOR>";
        return parseAdifLog(text).qsos.at(0);
    };
    AdifLog log;
    log.qsos.push_back(qso("FT-ROUNDUP", "20261205", "G4ABC", "<RST_SENT:3>549 <RST_RCVD:3>579 <STX:2>13 <SRX_STRING:2>MA "));
    log.qsos.push_back(qso("FT-ROUNDUP", "20261206", "K1ABC", "<RST_SENT:3>589 <RST_RCVD:3>529 <STX:2>14 <SRX:1>7 "));
    log.qsos.push_back(qso("FT-ROUNDUP", "20261206", "W9XYZ", "<RST_SENT:3>-10 "));   // no exchange
    log.qsos.push_back(qso("ARRL-FIELD-DAY", "20260627", "K1ABC", "<STX_STRING:5>1D DX <SRX_STRING:6>2B EMA "));
    log.qsos.push_back(qso("FT-ROUNDUP", "20251207", "N0ABC", "<RST_SENT:3>549 <RST_RCVD:3>579 <STX:1>1 <SRX:1>2 "));

    const auto events = contestEvents(log);
    CHECK(events.size() == 3);
    CHECK(events[0].id == "FT-ROUNDUP" && events[0].firstDate == "20251207" && events[0].qsos.size() == 1);
    CHECK(events[2].firstDate == "20261205" && events[2].lastDate == "20261206" && events[2].qsos.size() == 3);

    CHECK(cabrilloQsoLine(log.qsos[0], "") ==
          "QSO: 14075 DG 2026-12-05 1815 HA5XYZ        549 0013      G4ABC         579 MA");
    CHECK(cabrilloQsoLine(log.qsos[1], "").find("589 0014      K1ABC         529 0007") != std::string::npos);
    CHECK(cabrilloQsoLine(log.qsos[2], "").empty());
    CHECK(cabrilloQsoLine(log.qsos[3], "").find("1D DX         K1ABC         2B EMA") != std::string::npos);
    const auto vhf = qso("EU-VHF", "20260620", "G4ABC",
                         "<GRIDSQUARE:6>IO91NP <RST_SENT:2>54 <RST_RCVD:2>57 <STX:3>123 <SRX:2>71 ");
    CHECK(cabrilloQsoLine(vhf, "").find("540123 JN97AB G4ABC         570071 IO91NP") != std::string::npos);
    AdifQso two = qso("NA-VHF", "20260620", "K1ABC", "<GRIDSQUARE:4>FN42 ");
    two.set("BAND", "2m");
    CHECK(cabrilloQsoLine(two, "").find("QSO:   144 DG") == 0);
    CHECK(cabrilloQsoLine(two, "").find("JN97          K1ABC         FN42") != std::string::npos);

    // The application runs in the user's locale: a comma there must not cut off the kHz.
    for (const char* name : {"hu_HU.UTF-8", "de_DE.UTF-8", "fr_FR.UTF-8"})
        if (std::setlocale(LC_NUMERIC, name)) {
            CHECK(cabrilloQsoLine(log.qsos[0], "").find("QSO: 14075 ") == 0);
            std::setlocale(LC_NUMERIC, "C");
            break;
        }

    CabrilloHeader h;
    h.contest = cabrilloContestName("FT-ROUNDUP");
    h.call = "HA5XYZ";
    int skipped = 0;
    const std::string file = writeCabrillo(h, log, events[2], &skipped);
    CHECK(skipped == 1);
    CHECK(file.rfind("START-OF-LOG: 3.0\nCONTEST: FT8-RU\nCALLSIGN: HA5XYZ\nCATEGORY-OPERATOR: SINGLE-OP\n", 0) == 0);
    CHECK(file.find("END-OF-LOG:\n") != std::string::npos && file.find("W9XYZ") == std::string::npos &&
          file.find("N0ABC") == std::string::npos);

    const auto worked = contestWorked(log, "FT-ROUNDUP", "20261206");
    CHECK(worked.count(dupeKey("g4abc", "20m")) && !worked.count(dupeKey("G4ABC", "40m")));
    CHECK(!worked.count(dupeKey("N0ABC", "20m")));   // last year's
    CHECK(contestWorked(log, "", "20261206").empty());
}

// The application runs in the user's locale: numbers in files keep their decimal point.
static void testDecimalComma()
{
    bool comma = false;
    for (const char* name : {"hu_HU.UTF-8", "de_DE.UTF-8", "fr_FR.UTF-8"})
        if (std::setlocale(LC_NUMERIC, name)) {
            comma = true;
            break;
        }
    if (!comma) {
        std::printf("no comma locale here: decimal test skipped\n");
        return;
    }
    CtyDatabase cty;
    CHECK(cty.load("Hungary: 15: 28: EU: 47.12: -19.28: -1.0: HA:\n    HA,HG;\n"));
    const auto ha = cty.lookup("HA5XYZ");
    CHECK(ha && std::abs(cty.entities()[ha->entity].lat - 47.12) < 1e-9 &&
          std::abs(cty.entities()[ha->entity].lon - 19.28) < 1e-9);
    // A log without BAND: the band comes from the frequency.
    WorkedIndex w;
    CHECK(w.addAdif("<CALL:5>G4ABC <FREQ:5>3.573 <EOR>\n<CALL:5>K1ABC <FREQ:6>18.100 <EOR>\n", cty) == 2);
    CHECK(w.callWorked("G4ABC", "80m") && w.callWorked("K1ABC", "17m"));
    std::setlocale(LC_NUMERIC, "C");
}

// Web control: request parsing and who is let in.
static void testHttp()
{
    HttpRequest r;
    const std::string post = "POST /api/command?x=1 HTTP/1.1\r\nHost: pi:8073\r\nX-FT8Next: 1\r\n"
                             "Content-Length: 4\r\n\r\n{\"}}";
    CHECK(parseHttpRequest(post, r) == HttpParse::Ok);
    CHECK(r.method == "POST" && r.path == "/api/command" && r.body == "{\"}}" && r.headers.at("x-ft8next") == "1");
    for (size_t n : {0u, 10u, 40u, static_cast<unsigned>(post.size() - 1)})
        CHECK(parseHttpRequest(post.substr(0, n), r) == HttpParse::Incomplete);
    CHECK(parseHttpRequest("GET / HTTP/1.1\r\n\r\n", r) == HttpParse::Ok && r.body.empty());
    CHECK(parseHttpRequest("garbage\r\n\r\n", r) == HttpParse::Bad);
    CHECK(parseHttpRequest("GET x HTTP/1.1\r\n\r\n", r) == HttpParse::Bad);
    CHECK(parseHttpRequest("GET / HTTP/1.1\r\nno colon\r\n\r\n", r) == HttpParse::Bad);
    CHECK(parseHttpRequest("GET / HTTP/1.1\r\nX: " + std::string(9000, 'a'), r) == HttpParse::Bad);
    CHECK(parseHttpRequest("POST / HTTP/1.1\r\nContent-Length: 5000\r\n\r\n", r) == HttpParse::Bad);
    CHECK(parseHttpRequest("POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n", r) == HttpParse::Bad);
    CHECK(parseHttpRequest("POST / HTTP/1.1\r\nContent-Length: 4x\r\n\r\nabcd", r) == HttpParse::Bad);
    CHECK(parseHttpRequest("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n", r) == HttpParse::Bad);

    for (const char* ip : {"127.0.0.1", "10.1.2.3", "172.16.0.1", "172.31.255.255", "192.168.1.5", "169.254.9.9",
                           "100.64.0.1", "100.127.255.1", "::1", "::ffff:192.168.1.5", "fe80::1%wlan0", "fd7a:115c::1"})
        CHECK(isLocalAddress(ip));
    for (const char* ip : {"8.8.8.8", "172.32.0.1", "100.128.0.1", "192.169.0.1", "::ffff:1.2.3.4", "2a01:4f8::1",
                           "", "abc", "10.0.0", "10.0.0.1.5"})
        CHECK(!isLocalAddress(ip));
    for (const char* h : {"192.168.1.5:8073", "localhost", "localhost:8073", "[::1]:8073", "raspberrypi:8073",
                          "pi.local", "pi.lan:8073", "pi.tail1234.ts.net:8073", "100.74.71.83:8073"})
        CHECK(isLocalHostHeader(h));
    for (const char* h : {"evil.example.com:8073", "192.168.1.5.example.com", "evil.ts.net.example.com", "", ":8073"})
        CHECK(!isLocalHostHeader(h));
}

// The web page's waterfall: the level comes from the passband, not from the silent
// rest of a sideband receiver's spectrum.
static void testWebSpectrum()
{
    const double binHz = 12000.0 / 4096;
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> noise(-3.0f, 3.0f);
    std::vector<float> db(2048);
    for (size_t b = 0; b < db.size(); ++b) {
        const double hz = b * binHz;
        db[b] = (hz > 300 && hz < 2800 ? -40.0f : -80.0f) + noise(rng);
    }
    db[static_cast<size_t>(1500 / binHz)] = -15.0f;
    float floor = 0;
    const auto line = webSpectrum(db, binHz, floor);
    CHECK(line.size() == 600);
    int sum = 0;
    for (int i = 100; i < 500; ++i)   // 600..2600 Hz
        sum += static_cast<unsigned char>(line[i]);
    CHECK(sum / 400 < 80);
    CHECK(static_cast<unsigned char>(line[(1500 - 100) / 5]) > 150);
    CHECK(static_cast<unsigned char>(line[590]) == 0);   // beyond the filter
    // The level follows slowly, so one odd line does not flash.
    std::vector<float> loud(db.size(), -10.0f);
    const float before = floor;
    webSpectrum(loud, binHz, floor);
    CHECK(floor > before && floor < before + 5);
}

static void testQso()
{
    using S = QsoSequencer::Step;
    // We call CQ, W9XYZ answers, full exchange.
    QsoSequencer q;
    q.setStation("HA5XYZ", "JN97");
    q.callCq();
    CHECK(q.currentMessage() == "CQ HA5XYZ JN97");
    q.onReceived("K1ABC W9XYZ EN37", -5);           // not for us
    CHECK(q.dxCall().empty());
    auto r = q.onReceived("HA5XYZ W9XYZ EN37", -12);
    CHECK(r.changed && q.step() == S::SendReport && q.dxCall() == "W9XYZ" && q.dxGrid() == "EN37");
    CHECK(q.currentMessage() == "W9XYZ HA5XYZ -12");
    r = q.onReceived("HA5XYZ W9XYZ R-08", -11);
    CHECK(q.step() == S::SendRR73 && r.logQso && q.reportReceived() == "-08");
    CHECK(q.currentMessage() == "W9XYZ HA5XYZ RR73");
    q.onTransmitted();
    CHECK(q.step() == S::Done);
    r = q.onReceived("HA5XYZ W9XYZ 73", -11);
    CHECK(q.step() == S::Done && !r.logQso);

    // We answer a CQ.
    QsoSequencer a;
    a.setStation("HA5XYZ", "JN97");
    a.pick("CQ DX K1ABC FN42", -3);
    CHECK(a.step() == S::SendGrid && a.currentMessage() == "K1ABC HA5XYZ JN97");
    a.onReceived("HA5XYZ K1ABC -15", -4);
    CHECK(a.step() == S::SendRReport && a.currentMessage() == "K1ABC HA5XYZ R-04");
    r = a.onReceived("HA5XYZ K1ABC RR73", -4);
    CHECK(a.step() == S::Send73 && r.logQso && a.currentMessage() == "K1ABC HA5XYZ 73");
    a.onTransmitted();
    CHECK(a.step() == S::Done && !a.wantsToTransmit());

    // Retry limit.
    QsoSequencer t;
    t.setStation("HA5XYZ", "JN97");
    t.setMaxRetries(3);
    t.pick("CQ K1ABC FN42", -3);
    t.onTransmitted();
    t.onTransmitted();
    CHECK(t.wantsToTransmit());
    t.onTransmitted();
    CHECK(!t.wantsToTransmit());

    auto pm = parseMessage("CQ POTA K1ABC FN42");
    CHECK(pm.cq && pm.cqModifier == "POTA" && pm.from == "K1ABC" && pm.extra == "FN42");
    pm = parseMessage("<HA/K1ABC> W9XYZ RR73");
    CHECK(!pm.cq && pm.to == "HA/K1ABC" && pm.from == "W9XYZ" && pm.extra == "RR73");
}

static void testRealRecording()
{
    const std::string dir = FT8NEXT_TEST_DATA;
    WavData w;
    std::string err;
    CHECK(readWav(dir + "/20m_busy_01.wav", w, &err));
    if (w.samples.empty())
        return;
    const auto audio = resample(w.samples, w.sampleRate, kSampleRate);
    Decoder dec;
    CallsignHashTable ht;
    std::set<std::string> ours;
    for (const auto& d : dec.decode(audio.data(), static_cast<int>(audio.size()), &ht))
        ours.insert(d.text);
    // Reference lines: "000000 -16  0.8  338 ~  MESSAGE"
    std::ifstream ref(dir + "/20m_busy_01.wsjtx.txt");
    std::string line;
    int total = 0, matched = 0;
    while (std::getline(ref, line)) {
        const auto p = line.find("~  ");
        if (p == std::string::npos)
            continue;
        std::string msg = line.substr(p + 3);
        while (!msg.empty() && msg.back() == ' ')
            msg.pop_back();
        ++total;
        matched += ours.count(msg) > 0;
    }
    std::printf("real recording: %d of %d WSJT-X decodes found (%zu decodes in total)\n", matched, total, ours.size());
    CHECK(total > 0 && matched * 4 >= total * 3);   // at least 75 %
}

// Simple transmitter model: output power follows drive^2 up to saturation;
// beyond that the ALC acts in proportion to the overdrive.
static TxMeterSample radio(double gainDb, double sensDb, bool hasAlc, bool hasPower, double swr = 1.2)
{
    const double drive = std::pow(10.0, (gainDb + sensDb) / 10.0);   // 1.0 = full power
    TxMeterSample s;
    s.gainDb = gainDb;
    if (hasPower)
        s.power = 100.0 * std::min(drive, 1.0) + 0.3;   // watts, with meter offset
    if (hasAlc)
        s.alc = drive > 1.0 ? std::min(1.0, 0.5 * (drive - 1.0)) : 0.0;
    s.swr = swr;
    return s;
}

static TxLevelSearch::State runSearch(TxLevelSearch& t, double sensDb, bool alc, bool pwr, double swr = 1.2)
{
    for (int i = 0; i < 200 && t.state() == TxLevelSearch::State::Running; ++i)
        t.feed(radio(t.currentGainDb(), sensDb, alc, pwr, swr));
    return t.state();
}

static void testTxLevel()
{
    using S = TxLevelSearch::State;
    using R = TxLevelSearch::Reason;
    {   // full power reached at -12 dB: ALC knee just above -12
        TxLevelSearch t;
        CHECK(runSearch(t, 12.0, true, true) == S::Done);
        CHECK(t.reason() == R::AlcKnee);
        CHECK(t.resultDb() <= -12.0 && t.resultDb() >= -15.0);
    }
    {   // no ALC meter, power only: stop on the plateau
        TxLevelSearch t;
        CHECK(runSearch(t, 12.0, false, true) == S::Done);
        CHECK(t.reason() == R::PowerPlateau);
        CHECK(t.resultDb() <= -12.0 && t.resultDb() >= -14.0);
    }
    {   // very sensitive input: ALC acts from the first step, walk down
        TxLevelSearch t;
        CHECK(runSearch(t, 40.0, true, true) == S::Done);
        CHECK(t.reason() == R::AlcKnee);
        CHECK(t.resultDb() <= -40.0 && t.resultDb() >= -45.0);
    }
    {   // weak input: even 0 dB is not enough
        TxLevelSearch t;
        CHECK(runSearch(t, -6.0, true, true) == S::Done);
        CHECK(t.reason() == R::MaxDrive);
        CHECK(t.resultDb() == 0.0);
    }
    {   // bad antenna
        TxLevelSearch t;
        CHECK(runSearch(t, 12.0, true, true, 4.5) == S::Failed);
        CHECK(t.reason() == R::HighSwr);
    }
    {   // no meters at all
        TxLevelSearch t;
        CHECK(runSearch(t, 12.0, false, false) == S::Failed);
        CHECK(t.reason() == R::NoMeters);
    }
}

static void testFreqPlan()
{
    // Already clear: stay.
    CHECK(findClearFrequency({500, 2000}, 1200, 200, 2900) == 1200);
    // The screenshot case: TX 1436, RU3KV at 1454 -> must move clear of it.
    const auto f = findClearFrequency({1454, 1228, 1603}, 1436, 200, 2900);
    CHECK(f.has_value());
    if (f) {
        CHECK(!overlaps(*f, 1454));
        CHECK(!overlaps(*f, 1228));
        CHECK(!overlaps(*f, 1603));
        CHECK(std::abs(*f - 1436) < 200);
    }
    // Full band: no answer.
    std::vector<int> full;
    for (int x = 200; x <= 2900; x += 40)
        full.push_back(x);
    CHECK(!findClearFrequency(full, 1500, 200, 2900).has_value());
    CHECK(overlaps(1436, 1454));
    CHECK(!overlaps(1436, 1500));
}

// AP decoding: a weak "MYCALL DXCALL RR73" that the plain decoder mostly
// misses must come through once the decoder knows the QSO context, and pure
// noise must stay silent with every hypothesis active.
static void testApDecode()
{
    const std::string msg = "HG0MV R4ZZ RR73";
    const auto wave = synthesize(payloadToTones(*packMessage(msg)), 1234.0);
    const double sigma = 0.05;
    const double snrDb = -22.5;
    const double pNoise2500 = sigma * sigma * 2500.0 / 6000.0;
    const double amp = std::sqrt(2.0 * pNoise2500 * std::pow(10.0, snrDb / 10.0));
    DecoderOptions plainOpt;
    plainOpt.apEnabled = false;
    DecoderOptions apOpt;
    apOpt.apMyCall = "HG0MV";
    apOpt.apDxCall = "R4ZZ";
    Decoder plain(plainOpt), ap(apOpt);
    int nPlain = 0, nAp = 0;
    for (int t = 0; t < 20; ++t) {
        std::mt19937 rng(100 + t);
        std::normal_distribution<float> noise(0.0f, static_cast<float>(sigma));
        std::vector<float> slot(kSlotSamples);
        for (auto& v : slot)
            v = noise(rng);
        for (size_t i = 0; i < wave.size(); ++i)
            slot[6000 + i] += static_cast<float>(amp * wave[i]);
        for (const auto& d : plain.decode(slot.data(), static_cast<int>(slot.size())))
            nPlain += d.text == msg;
        for (const auto& d : ap.decode(slot.data(), static_cast<int>(slot.size()))) {
            if (d.text == msg) {
                ++nAp;
                CHECK(d.apType > 0);
            } else {
                std::fprintf(stderr, "FAIL unexpected AP decode: %s\n", d.text.c_str());
                ++failures;
            }
        }
    }
    std::printf("AP at %.1f dB: plain %d/20, with AP %d/20\n", snrDb, nPlain, nAp);
    CHECK(nAp >= nPlain + 5);

    int falses = 0;
    for (int t = 0; t < 100; ++t) {
        std::mt19937 rng(9000 + t);
        std::normal_distribution<float> noise(0.0f, static_cast<float>(sigma));
        std::vector<float> slot(kSlotSamples);
        for (auto& v : slot)
            v = noise(rng);
        falses += static_cast<int>(ap.decode(slot.data(), static_cast<int>(slot.size())).size());
    }
    CHECK(falses == 0);
}

// The sample datagram from pskreporter.info/pskdev.html must come out byte for byte.
static void testPskReporter()
{
    PskReceiver rx{"N1DQ", "FN42hn", "Homebrew v5.6", ""};
    std::vector<PskSpot> spots;
    PskSpot a;
    a.call = "N1DQ";
    a.frequencyHz = 14070567;
    a.mode = "PSK";
    a.timeUtc = 1200960084;
    spots.push_back(a);
    PskSpot b = a;
    b.call = "KB1MBX";
    b.frequencyHz = 14070987;
    b.timeUtc = 1200960104;
    spots.push_back(b);
    const auto pkt = PskReporterPacket::build(rx, spots, 1200960114, 1, 0, true, PskReporterPacket::Layout::Basic);
    const char* hex =
        "000A00AC479532720000000100000000"
        "0003002499920003000180 02FFFF0000768F8004FFFF0000768F8008FFFF0000768F0000"
        "0002002C9993000580 01FFFF0000768F800500040000768F800AFFFF0000768F800B00010000768F00960004"
        "99920020044E314451064 64E3432686E0D486F6D656272657720763 52E360000"
        "9993002C044E31445100D6B3270350534B0147953254"
        "064B42314D425800D6B4CB0350534B01479532680000";
    std::vector<uint8_t> want;
    std::string h;
    for (const char* p = hex; *p; ++p)
        if (*p != ' ')
            h += *p;
    for (size_t i = 0; i + 1 < h.size(); i += 2)
        want.push_back(static_cast<uint8_t>(std::stoi(h.substr(i, 2), nullptr, 16)));
    CHECK(want.size() == 172);
    CHECK(pkt == want);
    if (pkt != want)
        for (size_t i = 0; i < std::min(pkt.size(), want.size()); ++i)
            if (pkt[i] != want[i]) {
                std::fprintf(stderr, "  first difference at byte %zu: %02X vs %02X (sizes %zu/%zu)\n", i, pkt[i],
                             want[i], pkt.size(), want.size());
                break;
            }

    // Full layout: lengths are multiples of 4 and the header length is right.
    a.locator = "JN97";
    a.snr = -15;
    const auto full = PskReporterPacket::build({"HG0MV", "KN07", "FT-8 Next", "dipól"}, {a}, 1, 1, 7, true);
    CHECK(full.size() % 4 == 0);
    CHECK(((full[2] << 8) | full[3]) == static_cast<int>(full.size()));
}

static void testUsbTopology()
{
    const auto serial = usbLocationFromSysfs("/sys/devices/pci0000:00/0000:00:14.0/usb1/1-2/1-2.1/1-2.1:1.0/ttyUSB0");
    CHECK(serial.bus == 1 && serial.ports == std::vector<int>({2, 1}));
    // Built-in codec on the radio's own hub (IC-7300 style): siblings on hub 1-2.
    const auto codec = usbLocationFromSysfs("/sys/devices/pci0000:00/0000:00:14.0/usb1/1-2/1-2.2/1-2.2:1.0/sound/card2");
    CHECK(sharedHubDepth(serial, codec) == 1);
    // A webcam microphone on another root port: no shared hub.
    const auto cam = usbLocationFromSysfs("/sys/devices/pci0000:00/0000:00:14.0/usb1/1-5/1-5:1.2/sound/card3");
    CHECK(sharedHubDepth(serial, cam) == 0);
    // Composite device (serial and audio interfaces of one USB device).
    const auto comp = usbLocationFromSysfs("/sys/devices/pci0000:00/0000:00:14.0/usb3/3-4/3-4:1.0/sound/card1");
    const auto compSer = usbLocationFromSysfs("/sys/devices/pci0000:00/0000:00:14.0/usb3/3-4/3-4:1.3/ttyACM0");
    CHECK(sharedHubDepth(comp, compSer) == 1);
    // Different buses.
    CHECK(sharedHubDepth(serial, comp) == -1);
    CHECK(!usbLocationFromSysfs("/sys/devices/pci0000:00/0000:00:1f.3/sound/card0").valid());

    // Windows location paths: a CP2105 interface and a codec on the radio's own hub.
    const auto wSer = usbLocationFromWindowsPath("PCIROOT(0)#PCI(1400)#USBROOT(0)#USB(2)#USB(1)#USBMI(0)");
    const auto wCodec = usbLocationFromWindowsPath("PCIROOT(0)#PCI(1400)#USBROOT(0)#USB(2)#USB(2)");
    const auto wCam = usbLocationFromWindowsPath("PCIROOT(0)#PCI(1400)#USBROOT(0)#USB(5)");
    const auto wOther = usbLocationFromWindowsPath("PCIROOT(0)#PCI(0D00)#USBROOT(0)#USB(2)#USB(2)");
    CHECK(wSer.valid() && wSer.ports == std::vector<int>({2, 1}));
    CHECK(sharedHubDepth(wSer, wCodec) == 1);
    CHECK(sharedHubDepth(wSer, wCam) == 0);
    CHECK(sharedHubDepth(wSer, wOther) == -1);
    CHECK(!usbLocationFromWindowsPath("ACPI(_SB_)#ACPI(PCI0)#ACPI(XHC_)#ACPI(RHUB)#ACPI(HS02)").valid());
    CHECK(!usbLocationFromWindowsPath("PCIROOT(0)#PCI(1F03)").valid());
}

static void testGeo()
{
    const auto kn07 = gridToLatLon("KN07");
    const auto jn97 = gridToLatLon("JN97");
    CHECK(kn07 && std::fabs(kn07->lat - 47.5) < 1e-9 && std::fabs(kn07->lon - 21.0) < 1e-9);
    CHECK(jn97 && std::fabs(jn97->lon - 19.0) < 1e-9);
    // 2 degrees of longitude at 47.5 N: about 150 km, due east.
    const double d = distanceKm(*jn97, *kn07);
    CHECK(d > 148 && d < 152);
    const double b = bearingDeg(*jn97, *kn07);
    CHECK(b > 88 && b < 92);
    CHECK(latLonToGrid(*gridToLatLon("JN97hm"), 6) == "JN97hm");
    CHECK(!gridToLatLon("ZZ99").has_value());
    // London -> New York about 5570 km.
    const double ln = distanceKm({51.507, -0.128}, {40.713, -74.006});
    CHECK(ln > 5540 && ln < 5600);
    // Projection round trip.
    const LatLon c{47.5, 21.0}, p{-33.9, 151.2};
    const auto q = azimuthalUnproject(c, azimuthalProject(c, p));
    CHECK(q && std::fabs(q->lat - p.lat) < 1e-6 && std::fabs(q->lon - p.lon) < 1e-6);
    const auto gc = greatCircle(c, p, 11);
    CHECK(gc.size() == 11 && std::fabs(gc.back().lat - p.lat) < 1e-6);
    // June solstice noon UTC: sun near 23.4 N, near 0 E.
    const auto sun = subsolarPoint(1781179200.0);   // 2026-06-11 12:00 UTC
    CHECK(sun.lat > 22.5 && sun.lat < 23.5);
    CHECK(std::fabs(sun.lon) < 3.0);
}

// FT4: frame layout, scrambling, and an encode -> synthesize -> decode round
// trip with overlapping signals, plus AP on a weak RR73.
static void testFt4()
{
    const auto p = *packMessage("CQ HG0MV KN07");
    CHECK(ft4::scramble(ft4::scramble(p)) == p);
    const auto cw = ft4::encodeCodeword(p);
    CHECK(parityErrors(cw) == 0 && crcMatches(cw));
    const auto t = ft4::codewordToTones(cw);
    CHECK(t[0] == 0 && t[104] == 0);
    for (int g = 0; g < 4; ++g)
        for (int i = 0; i < 4; ++i)
            CHECK(t[ft4::kSyncPos[g] + i] == ft4::kCostas[g][i]);
    for (int v : t)
        CHECK(v < 4);
    CHECK(ft4::synthesize(t, 1000.0).size() == size_t(ft4::kNumSymbols * ft4::kSymbolSamples));

    std::mt19937 rng(4);
    std::vector<float> slot(ft4::kSlotSamples, 0.0f);
    const std::vector<std::pair<std::string, double>> msgs = {
        {"CQ HG0MV KN07", 800.0}, {"SP6AXW HG0MV -05", 1500.0}, {"HG0MV SP6AXW R-11", 1560.0}, {"CQ TEST DL1ABC JO62", 2300.0}};
    for (const auto& [text, f] : msgs) {
        auto w = ft4::synthesize(ft4::payloadToTones(*packMessage(text)), f);
        for (size_t i = 0; i < w.size(); ++i)
            slot[6000 + i] += 0.05f * w[i];
    }
    std::normal_distribution<float> noise(0.0f, 0.05f);
    for (auto& v : slot)
        v += noise(rng);
    Ft4Decoder dec;
    const auto res = dec.decode(slot.data(), static_cast<int>(slot.size()));
    for (const auto& [text, f] : msgs) {
        bool found = false;
        for (const auto& d : res)
            if (d.text == text && std::fabs(d.freq - f) < 2.0 && std::fabs(d.dt) < 0.03)
                found = true;
        if (!found) {
            std::fprintf(stderr, "FAIL FT4 decode missing: %s\n", text.c_str());
            ++failures;
        }
    }
    CHECK(res.size() == msgs.size());

    // AP: weak RR73 from the QSO partner.
    const std::string msg = "HG0MV R4ZZ RR73";
    const auto wave = ft4::synthesize(ft4::payloadToTones(*packMessage(msg)), 1234.0);
    const double sigma = 0.05, snrDb = -18.5;
    const double amp = std::sqrt(2.0 * sigma * sigma * 2500.0 / 6000.0 * std::pow(10.0, snrDb / 10.0));
    DecoderOptions plainOpt;
    plainOpt.apEnabled = false;
    DecoderOptions apOpt;
    apOpt.apMyCall = "HG0MV";
    apOpt.apDxCall = "R4ZZ";
    Ft4Decoder plain(plainOpt), ap(apOpt);
    int nPlain = 0, nAp = 0;
    for (int k = 0; k < 20; ++k) {
        std::mt19937 r2(500 + k);
        std::normal_distribution<float> n2(0.0f, static_cast<float>(sigma));
        std::vector<float> s2(ft4::kSlotSamples);
        for (auto& v : s2)
            v = n2(r2);
        for (size_t i = 0; i < wave.size(); ++i)
            s2[6000 + i] += static_cast<float>(amp * wave[i]);
        for (const auto& d : plain.decode(s2.data(), static_cast<int>(s2.size())))
            nPlain += d.text == msg;
        for (const auto& d : ap.decode(s2.data(), static_cast<int>(s2.size()))) {
            if (d.text == msg)
                ++nAp;
            else {
                std::fprintf(stderr, "FAIL unexpected FT4 AP decode: %s\n", d.text.c_str());
                ++failures;
            }
        }
    }
    std::printf("FT4 AP at %.1f dB: plain %d/20, with AP %d/20\n", snrDb, nPlain, nAp);
    CHECK(nAp >= nPlain + 5);
}

// Country lookup and worked-before alerts.
static void testAlerts()
{
    std::ifstream f(FT8NEXT_CTY_DAT);
    std::stringstream ss;
    ss << f.rdbuf();
    CtyDatabase cty;
    CHECK(cty.load(ss.str()));
    CHECK(cty.entities().size() > 300);
    CHECK(!cty.version().empty());
    auto name = [&](const char* call) {
        const auto ci = cty.lookup(call);
        return ci ? cty.entities()[ci->entity].name : std::string("?");
    };
    CHECK(name("HG0MV") == "Hungary");
    CHECK(name("HG0MV/P") == "Hungary");
    CHECK(name("DL/HG0MV") == "Fed. Rep. of Germany");
    CHECK(name("HG0MV/DL") == "Fed. Rep. of Germany");
    CHECK(name("K1JT") == "United States");
    CHECK(name("W1AW/4") == "United States");
    CHECK(name("KH6ABC") == "Hawaii");
    CHECK(name("IT9AOI") == "Italy");
    CHECK(name("R4ZZ") == "European Russia");
    CHECK(name("UA9AA") == "Asiatic Russia");
    CHECK(name("VK2ABC") == "Australia");
    CHECK(!cty.lookup("<...>"));
    const auto ha = cty.lookup("HA5XYZ");
    CHECK(ha && ha->cqZone == 15 && ha->continent == "EU");

    const std::string adif = "FT-8 Next ADIF log\n<ADIF_VER:5>3.1.4 <EOH>\n"
                             "<CALL:4>R4ZZ <GRIDSQUARE:4>LO07 <MODE:3>FT8 <BAND:3>40m <EOR>\n"
                             "<call:6>SP6AXW <gridsquare:6>JO81aa <freq:8>14.07500 <eor>\n";
    const auto recs = parseAdif(adif);
    CHECK(recs.size() == 2 && recs[1].at("GRIDSQUARE") == "JO81aa");
    WorkedIndex w;
    CHECK(w.addAdif(adif, cty) == 2);
    CHECK(w.callWorked("R4ZZ") && w.callWorked("R4ZZ", "40m") && !w.callWorked("R4ZZ", "20m"));
    CHECK(w.callWorked("SP6AXW", "20m"));
    AlertOptions all;
    all.newGridBand = all.newCall = all.newCallBand = true;
    CHECK(w.classify("JA1ABC", "PM95", "40m", cty, all) == Alert::NewDxcc);
    CHECK(w.classify("SP9XYZ", "KO00", "40m", cty, all) == Alert::NewDxccBand);    // Poland only on 20m
    CHECK(w.classify("SP9XYZ", "KO00", "20m", cty, all) == Alert::NewGrid);
    CHECK(w.classify("SP9XYZ", "JO81", "20m", cty, all) == Alert::NewCall);
    CHECK(w.classify("SP6AXW", "JO81", "20m", cty, all) == Alert::None);
    CHECK(w.classify("SP6AXW", "", "40m", cty, all) == Alert::NewDxccBand);
    AlertOptions dxOnly;
    dxOnly.newDxccBand = dxOnly.newGrid = false;
    CHECK(w.classify("SP9XYZ", "KO00", "40m", cty, dxOnly) == Alert::None);
}

// Editable ADIF log: parse, change, write back without losing fields.
static void testAdifLog()
{
    const std::string text = "FT-8 Next ADIF log\n<ADIF_VER:5>3.1.4 <PROGRAMID:9>FT-8 Next <EOH>\n"
                             "<CALL:4>R4ZZ <GRIDSQUARE:4>LO07 <MODE:3>FT8 <QSO_DATE:8>20261207 <TIME_ON:6>194700 "
                             "<BAND:3>40m <FREQ:8>7.075500 <APP_X_FOO:3:S>bar <EOR>\n"
                             "<call:6>M7LYG <mode:4>MFSK <submode:3>FT4 <qso_date:8>20261208 <time_on:4>1922 "
                             "<comment:6>Füred <eor>\n";
    auto log = parseAdifLog(text);
    CHECK(log.header.rfind("FT-8 Next ADIF log", 0) == 0 && log.header.find("<EOH>\n") != std::string::npos);
    CHECK(log.qsos.size() == 2);
    if (log.qsos.size() != 2)
        return;
    CHECK(log.qsos[0].get("call") == "R4ZZ" && log.qsos[0].mode() == "FT8");
    CHECK(log.qsos[1].mode() == "FT4" && log.qsos[1].get("COMMENT") == "Füred");
    CHECK(log.qsos[1].startKey() == "20261208192200");
    CHECK(log.qsos[0].fields.back().type == "S");
    // Round trip keeps everything.
    const std::string out = writeAdifLog(log);
    const auto again = parseAdifLog(out);
    CHECK(again.qsos.size() == 2 && again.header == log.header);
    CHECK(again.qsos[0].get("APP_X_FOO") == "bar" && again.qsos[0].fields.size() == log.qsos[0].fields.size());
    CHECK(out.find("<APP_X_FOO:3:S>bar") != std::string::npos);
    CHECK(out.find("<COMMENT:6>Füred") != std::string::npos);   // byte length
    // Edits.
    auto& q = log.qsos[0];
    q.set("CALL", "R4ZZ/P");
    q.set("comment", "first");
    q.set("GRIDSQUARE", "");
    CHECK(q.fields[0].value == "R4ZZ/P" && !q.has("GRIDSQUARE") && q.fields.back().name == "COMMENT");
    q.setMode("FT4");
    CHECK(q.get("MODE") == "MFSK" && q.get("SUBMODE") == "FT4" && q.mode() == "FT4");
    q.setMode("ft8");
    CHECK(q.get("MODE") == "FT8" && !q.has("SUBMODE"));
    log.qsos.erase(log.qsos.begin() + 1);
    CHECK(parseAdifLog(writeAdifLog(log)).qsos.size() == 1);
    // Header written as tags only, and a log with no header at all.
    const auto bare = parseAdifLog("<ADIF_VER:5>3.1.4 <EOH>\n<CALL:5>HG0MV <EOR>");
    CHECK(bare.qsos.size() == 1 && bare.qsos[0].fields.size() == 1 && bare.header.find("ADIF_VER") != std::string::npos);
    const auto none = parseAdifLog("<CALL:5>HG0MV <EOR>\n");
    CHECK(none.header.empty() && none.qsos.size() == 1);
    CHECK(writeAdifLog(none).rfind(defaultAdifHeader(), 0) == 0);
    CHECK(parseAdifLog("").qsos.empty());
}

// LoTW / QRZ upload helpers.
static void testWavelog()
{
    CHECK(wavelogUrl("https://log.example.com", "qso") == "https://log.example.com/index.php/api/qso");
    CHECK(wavelogUrl(" log.example.com/ ", "qso") == "https://log.example.com/index.php/api/qso");
    CHECK(wavelogUrl("http://192.168.1.5/wavelog/index.php/", "qso") == "http://192.168.1.5/wavelog/index.php/api/qso");
    CHECK(wavelogUrl("https://x.hu/index.php/api/qso", "station_info") == "https://x.hu/index.php/api/station_info");
    CHECK(wavelogUrl("  ", "qso").empty());

    CHECK(wavelogUrl("/", "qso").empty());
    CHECK(wavelogUrl("https://", "qso").empty());
    CHECK(wavelogUrl("/index.php", "qso").empty());
    CHECK(wavelogUrl("/index.php://", "qso").empty());

    using K = UploadOutcome;
    // Wavelog before 1.9.1 sends no count: the QSO is in.
    CHECK(wavelogOutcome(201, "created", -1, "").kind == K::Ok);
    const auto broken = wavelogOutcome(500, "", -1, "");
    CHECK(broken.detail == "HTTP 500" && broken.text != wavelogOutcome(0, "", -1, "").text);
    CHECK(wavelogOutcome(400, "abort", 1, "O&#039;x &quot;y&quot;\nz &amp; w").detail == "O'x \"y\" z & w");
    std::string longText(199, 'a');
    longText += "\xc3\xa9 more";   // a two-byte letter on the limit
    CHECK(wavelogOutcome(400, "abort", 1, longText).detail == std::string(199, 'a'));
    CHECK(wavelogOutcome(201, "created", 1, "").kind == K::Ok);
    CHECK(wavelogOutcome(201, "created", 0, "").kind == K::Fail);
    CHECK(wavelogOutcome(400, "abort", 1, "Date/Time: 2026-12-26 10:00:00 Callsign: K1ABC Band: 20m Duplikat<br>").kind == K::Duplicate);
    const auto differs = wavelogOutcome(400, "abort", 1, "Differing station callsign <b>HA5XYZ/P</b>: SKIPPED<br>");
    CHECK(differs.kind == K::Fail && differs.detail == "Differing station callsign HA5XYZ/P: SKIPPED");
    CHECK(wavelogOutcome(0, "", 0, "").kind == K::Retry);
    CHECK(wavelogOutcome(429, "", 0, "").kind == K::Retry);
    CHECK(wavelogOutcome(502, "", 0, "").kind == K::Retry);
    CHECK(wavelogOutcome(401, "failed", 0, "missing or wrong api key").kind == K::Blocked);
    const auto station = wavelogOutcome(401, "failed", 0, "station id does not belong to the API key owner.");
    CHECK(station.kind == K::Blocked && station.text != wavelogOutcome(401, "failed", 0, "missing or wrong api key").text);
    CHECK(wavelogOutcome(403, "failed", 0, "").kind == K::Blocked);
    CHECK(wavelogOutcome(404, "", 0, "").kind == K::Blocked);
    CHECK(wavelogOutcome(200, "", 0, "").kind == K::Blocked);
    CHECK(wavelogOutcome(301, "", 0, "").kind == K::Blocked);
}

static void testQsl()
{
    auto r = parseQrzResponse("RESULT=OK&LOGIDS=130877825&COUNT=1\n");
    CHECK(r["RESULT"] == "OK" && r["LOGIDS"] == "130877825" && r["COUNT"] == "1");
    CHECK(qrzOutcome(r).kind == UploadOutcome::Ok);
    r = parseQrzResponse("RESULT=FAIL&REASON=Unable+to+add+QSO+to+database%3A+duplicate&COUNT=0");
    CHECK(r["REASON"] == "Unable to add QSO to database: duplicate");
    CHECK(qrzOutcome(r).kind == UploadOutcome::Duplicate);
    CHECK(qrzOutcome(parseQrzResponse("RESULT=AUTH")).kind == UploadOutcome::Fail);
    CHECK(qrzOutcome(parseQrzResponse("<html>")).kind == UploadOutcome::Retry);
    CHECK(tqslOutcome(0).kind == UploadOutcome::Ok);
    CHECK(tqslOutcome(8).kind == UploadOutcome::Duplicate);
    CHECK(tqslOutcome(11).kind == UploadOutcome::Retry);
    CHECK(tqslOutcome(4).kind == UploadOutcome::Fail);
    const auto locs = parseStationLocations(
        "<StationDataFile>\n<StationData name=\"Home &amp; QTH\">\n<CALL>HG0MV</CALL>\n</StationData>\n"
        "<StationData name=\"Portable\"><CALL>HG0MV</CALL></StationData></StationDataFile>");
    CHECK(locs.size() == 2 && locs[0] == "Home & QTH" && locs[1] == "Portable");
}

// SNTP offset/delay arithmetic, request matching, the 2036 wrap and the verdict.
static void testTimeSync()
{
    auto reply = [](UnixUs t1, UnixUs t2, UnixUs t3, int stratum = 2) {
        std::array<uint8_t, 48> p {};
        p[0] = (0 << 6) | (4 << 3) | 4;
        p[1] = static_cast<uint8_t>(stratum);
        const auto a = sntpRequest(t1), b = sntpRequest(t2), c = sntpRequest(t3);
        std::copy(a.begin() + 40, a.end(), p.begin() + 24);   // originate = our transmit
        std::copy(b.begin() + 40, b.end(), p.begin() + 32);   // receive
        std::copy(c.begin() + 40, c.end(), p.begin() + 40);   // transmit
        return p;
    };
    for (UnixUs base : {UnixUs(1765400000) * 1000000 + 123456, UnixUs(2240000000) * 1000000 + 987654}) {
        // Server 250 ms ahead, 20 ms each way, 1 ms in the server.
        const UnixUs t1 = base, t2 = base + 270000, t3 = t2 + 1000, t4 = base + 41000;
        const auto p = reply(t1, t2, t3);
        const auto s = sntpParse(p.data(), p.size(), t1, t4);
        CHECK(s.ok);
        CHECK(std::fabs(s.offsetMs - 250.0) < 0.01);
        CHECK(std::fabs(s.delayMs - 40.0) < 0.01);
        CHECK(s.stratum == 2);
        // A reply to another request is refused.
        CHECK(!sntpParse(p.data(), p.size(), t1 + 1000, t4).ok);
        // Unsynchronised server (stratum 0 = kiss-o'-death) is refused.
        const auto k = reply(t1, t2, t3, 0);
        CHECK(!sntpParse(k.data(), k.size(), t1, t4).ok);
        CHECK(!sntpParse(p.data(), 40, t1, t4).ok);
    }
    const auto req = sntpRequest(0);
    CHECK(req[0] == 0x23);

    std::vector<SntpSample> ss(3);
    ss[0] = {true, 30, 80, 2, ""};
    ss[1] = {true, 12, 15, 2, ""};
    ss[2] = {false, 0, 1, 0, "x"};
    CHECK(bestSntpSample(ss) && bestSntpSample(ss)->offsetMs == 12);
    CHECK(!bestSntpSample({}));

    const auto st = dtStats({0.1f, 0.2f, 0.3f, 0.4f, 5.0f});
    CHECK(st.count == 5);
    CHECK(std::fabs(st.median - 0.3) < 1e-6);
    CHECK(std::fabs(st.mean - 1.2) < 1e-6);
    CHECK(std::fabs(st.spread - 0.1) < 1e-6);
    CHECK(std::fabs(dtStats({0.1f, 0.3f}).median - 0.2) < 1e-6);
    CHECK(dtStats({}).count == 0);

    ClockInputs in;
    CHECK(assessClock(in).level == ClockLevel::Unknown);
    in.daemonSynced = true;
    CHECK(assessClock(in).level == ClockLevel::Ok);
    in.ntpOffsetMs = -300;   // clock 300 ms fast
    auto v = assessClock(in);
    CHECK(v.level == ClockLevel::Warn && v.reason == ClockVerdict::Reason::Offset);
    CHECK(v.clockErrorMs && *v.clockErrorMs == 300);
    in.ntpOffsetMs = 900;
    CHECK(assessClock(in).level == ClockLevel::Bad);
    in.ntpOffsetMs = 20;
    in.daemonSynced = false;
    v = assessClock(in);
    CHECK(v.level == ClockLevel::Warn && v.reason == ClockVerdict::Reason::NotSynced);
    in.ntpOffsetMs.reset();
    CHECK(assessClock(in).level == ClockLevel::Bad);
    // DT alone, only with enough decodes.
    ClockInputs d;
    d.dt.count = 5;
    d.dt.median = 1.5;
    CHECK(assessClock(d).level == ClockLevel::Unknown);
    d.dt.count = 20;
    CHECK(assessClock(d).level == ClockLevel::Bad);
    d.dt.median = -0.7;
    CHECK(assessClock(d).level == ClockLevel::Warn);
    d.dt.median = 0.1;
    CHECK(assessClock(d).level == ClockLevel::Ok);
}

static void testBandWatch()
{
    const std::string xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<receptionReports currentSeconds=\"1765400000\">\n"
        "<lastSequenceNumber value=\"123456\"/>\n"
        "<activeReceiver callsign=\"HA5XX\" locator=\"JN97\" frequency=\"14075000\" mode=\"FT8\"/>\n"
        "<receptionReport receiverCallsign=\"k1abc\" receiverLocator=\"FN42hn\" senderCallsign=\"HG0MV\" "
        "senderLocator=\"KN07\" frequency=\"14075123\" flowStartSeconds=\"1765399900\" mode=\"FT8\" sNR=\"-12\"/>\n"
        "<receptionReport receiverCallsign=\"K1ABC\" receiverLocator=\"FN42hn\" senderCallsign=\"HG0MV\" "
        "senderLocator=\"KN07\" frequency=\"14075200\" flowStartSeconds=\"1765399960\" mode=\"FT8\" sNR=\"-5\"/>\n"
        "<receptionReport receiverCallsign=\"OE1AB\" receiverLocator=\"JN88\" senderCallsign=\"HG0MV\" "
        "frequency=7075000 flowStartSeconds=1765399950 mode=\"FT8\"/>\n"
        "<receptionReport receiverCallsign=\"OLD1\" receiverLocator=\"JN88\" senderCallsign=\"HG0MV\" "
        "frequency=\"7075000\" flowStartSeconds=\"1765390000\" mode=\"FT8\"/>\n"
        "<receptionReport receiverCallsign=\"A&amp;B\" senderCallsign=\"HG0MV\" frequency=\"9000000\" "
        "flowStartSeconds=\"1765399950\"/>\n"
        "</receptionReports>\n";
    const auto r = parsePskQuery(xml);
    CHECK(r.ok);
    CHECK(r.lastSequenceNumber == 123456);
    CHECK(r.reports.size() == 5);
    CHECK(r.reports[0].receiverCall == "K1ABC" && r.reports[0].snr && *r.reports[0].snr == -12);
    CHECK(r.reports[2].frequencyHz == 7075000 && !r.reports[2].snr);   // bare attribute values
    CHECK(r.reports[4].receiverCall == "A&B");

    CHECK(bandIndexOf(14074000) >= 0 && std::string(amateurBands()[bandIndexOf(14074000)].name) == "20 m");
    CHECK(bandIndexOf(9000000) == -1);
    CHECK(std::string(amateurBands()[bandIndexOf(50313000)].name) == "6 m");

    const auto bands = summarizeBands(r.reports, Side::HeardMe, "KN07", "hg0mv", 1765400000, 1800);
    CHECK(bands.size() == amateurBands().size());
    const auto& b20 = bands[bandIndexOf(14074000)];
    CHECK(b20.reports == 2 && b20.stations == 1 && b20.bestSnr && *b20.bestSnr == -5);
    CHECK(b20.farthestCall == "K1ABC" && b20.maxKm > 6000 && b20.maxKm < 9000);
    CHECK(b20.latest == 1765399960);
    CHECK(b20.opening == Opening::Weak);
    const auto& b40 = bands[bandIndexOf(7074000)];
    CHECK(b40.stations == 1 && b40.farthest.size() == 1 && b40.farthest[0].first == "OE1AB");   // OLD1 too old
    CHECK(bands[bandIndexOf(21074000)].opening == Opening::None);

    // The other side: reports by receivers near me, the far end is the sender.
    std::vector<ReceptionReport> near;
    for (int i = 0; i < 12; ++i)
        near.push_back({"HA5RX", "KN07", "W" + std::to_string(i) + "AA", "FN42", "FT8", 28074000, 1765399999, -10});
    near.push_back({"HA5RX", "KN07", "HG0MV", "KN07", "FT8", 28074000, 1765399999, 0});   // myself: ignored
    const auto nb = summarizeBands(near, Side::NearMe, "KN07ab", "HG0MV", 1765400000, 900);
    const auto& b10 = nb[bandIndexOf(28074000)];
    CHECK(b10.stations == 12 && b10.opening == Opening::Good && b10.farthest.size() == 5);

    CHECK(rateOpening(0, 0) == Opening::None);
    CHECK(rateOpening(2, 300) == Opening::Weak);
    CHECK(rateOpening(3, 800) == Opening::Open);
    CHECK(rateOpening(8, 0) == Opening::Open);
    CHECK(rateOpening(3, 6000) == Opening::Good);

    const auto bad = parsePskQuery("Your IP has made too many requests\n");
    CHECK(!bad.ok && bad.error.find("too many") != std::string::npos);
}

static void testLotwUsers()
{
    LotwUsers u;
    const std::string csv = "1A0C,2026-07-27,15:21:03\r\n"
                            "HA5XYZ,2025-12-25,00:00:00\n"
                            "DL1OLD,2025-12-24,23:59:59\n"
                            "2A/DJ6AU,2026-01-04,22:24:58\n"
                            "<html>not a row</html>\n"
                            ",2026-01-01,00:00:00\n"
                            "K1BAD,yesterday,00:00:00";
    CHECK(u.load(csv, "2025-12-25") == 3);
    CHECK(u.lastUpload("1A0C") == "2026-07-27");
    CHECK(u.lastUpload("HA5XYZ") == "2025-12-25");     // on the cutoff day
    CHECK(u.lastUpload("DL1OLD").empty());             // too old
    CHECK(u.lastUpload("2A/DJ6AU") == "2026-01-04");
    CHECK(u.lastUpload("DJ6AU").empty());              // exact call only
    CHECK(u.lastUpload("K1BAD").empty());
    CHECK(u.load("", "2025-12-25") == 0);
    CHECK(u.lastUpload("1A0C").empty());               // load replaces
}

int main()
{
    testTimeSync();
    testBandWatch();
    testLotwUsers();
    testQsl();
    testWavelog();
    testAdifLog();
    testAlerts();
    testFt4();
    testGeo();
    testUsbTopology();
    testPskReporter();
    testFreqPlan();
    testApDecode();
    testTxLevel();
    testRealRecording();
    testQso();
    testQsoNonStandardCall();
    testMessages();
    testCodec();
    testLdpcNoisy();
    testDecodeSynthetic();
    testDecodeEarlySignal();
    testDecodeFading();
    testDecodeWeak();
    testHound();
    testContestMessages();
    testQsoGridContest();
    testQsoExchangeContest();
    testQsoEuVhf();
    testCabrillo();
    testDecimalComma();
    testHttp();
    testWebSpectrum();
    if (failures)
        std::fprintf(stderr, "%d failure(s)\n", failures);
    else
        std::printf("all tests passed\n");
    return failures ? 1 : 0;
}
