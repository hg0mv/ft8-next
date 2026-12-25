// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - 77-bit FT8 message source encoding (pack / unpack).
#pragma once
#include "protocol.hpp"
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace ft8 {

// Remembers callsigns seen on air so that hashed (<...>) references can be shown.
class CallsignHashTable {
public:
    void add(const std::string& call);
    std::optional<std::string> lookup(uint32_t hash, int bits) const;

    static uint32_t hash(const std::string& call, int bits);   // bits = 10, 12 or 22

private:
    mutable std::mutex mutex_;
    std::unordered_map<uint32_t, std::string> h22_;
};

enum class MessageType {
    FreeText,      // i3=0 n3=0
    DXpedition,    // i3=0 n3=1
    Telemetry,     // i3=0 n3=5
    Standard,      // i3=1 (or 2 with /P)
    NonStandard,   // i3=4
    FieldDay,      // i3=0 n3=3/4
    Roundup,       // i3=3, FT (RTTY) Roundup
    EuVhf,         // i3=5
    Unsupported,
};

struct DecodedMessage {
    MessageType type = MessageType::Unsupported;
    std::string text;
};

// Text -> 77-bit payload. Chooses the message type automatically:
// standard (i3=1/2), non-standard callsign (i3=4), telemetry, free text.
// Returns nullopt if the text cannot be represented in any type.
std::optional<Payload> packMessage(const std::string& text, CallsignHashTable* hashes = nullptr);

// 77-bit payload -> text.
DecodedMessage unpackMessage(const Payload& payload, CallsignHashTable* hashes = nullptr);

// Normalise user input: upper case, single spaces, trimmed.
std::string normaliseMessage(const std::string& text);

// Maidenhead helpers
bool isGrid4(const std::string& s);
bool isStandardCallsign(const std::string& s);   // packable into 28 bits

} // namespace ft8
