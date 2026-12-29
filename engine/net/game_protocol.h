#pragma once
// Packets between two games (docs/module-net.md "Protocol between games"). Our own protocol, not the one of the
// original. One UDP datagram per packet, at most kMaxDatagram bytes, little-endian.
// Every reader returns nothing for a packet that is too short, too long or has a value out of range.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "net/lobby_protocol.h"
#include "net/wire.h"

namespace nfsu::net {

constexpr uint16_t kGameProtocolVersion = 1;
constexpr uint16_t kDefaultGamePort = 3658;  // as Speed.exe 1.4, 0x6f1f3c
constexpr uint8_t kMaxPlayers = 4;           // the host and three slots, Speed.exe 1.4, 0x73ddc0 to 0x73de20
constexpr uint8_t kHostPlayer = 0;
constexpr size_t kMaxPlayerNameBytes = 12;  // length of a profile name, Speed.exe 1.4, 0x417700
constexpr size_t kGameHeaderBytes = 16;
constexpr size_t kLinkHeaderBytes = kGameHeaderBytes + 4;
constexpr size_t kMaxPayloadBytes = kMaxDatagram - kLinkHeaderBytes - 2;
// Questions of strangers are at least as long as any answer, so a forged sender gains nothing.
constexpr size_t kStrangerPacketBytes = 128;

enum class GameMsg : uint8_t {
    // Before the connection. The token of the header is a number the asking game chose, the answer repeats it.
    Discover = 1,  // to everyone on the LAN: who hosts?
    Offer = 2,     // the answer of a host: HostInfo
    Join = 3,      // JoinRequest
    Welcome = 4,   // the answer: WelcomeInfo
    Refused = 5,   // the answer: EndReason
    // Inside a connection. The token is the one of WelcomeInfo, a sequence number and an acknowledgement follow.
    KeepAlive = 6,
    Reliable = 7,  // one RosterMessage, arrives exactly once and in order
    State = 8,     // game data where only the newest counts
    Leave = 9,     // EndReason
};

// Why a connection was refused or has ended.
enum class EndReason : uint8_t {
    Left = 1,
    HostClosed = 2,
    TimedOut = 3,
    Overflow = 4,  // the other side stopped confirming messages
    Full = 5,
    Closed = 6,  // the host takes no players now, the race has started
    ProtocolVersion = 7,
    GameVersion = 8,
    NoAnswer = 9,
};
const char* end_reason_text(EndReason reason);

struct GameHeader {
    uint16_t version = kGameProtocolVersion;
    GameMsg type = GameMsg::Discover;
    uint8_t player = 0;  // State: who drives the car, the host passes the packet on unchanged. Otherwise the sender
    uint64_t token = 0;
};

// What a host shows on the LAN.
struct HostInfo {
    std::string name;
    uint8_t players = 1;
    uint8_t max_players = kMaxPlayers;
    uint8_t mode = 0;  // game::RaceMode as a number
    bool open = true;  // takes players now
    uint32_t game_version = 0;
    std::string version{};  // as text, empty: a host that sends none; NOLINT(readability-redundant-member-init)
};

struct JoinRequest {
    uint32_t game_version = 0;
    std::string name;
};

struct WelcomeInfo {
    uint64_t token = 0;  // names the connection from now on, only host and player know it
    uint8_t player = 1;
};

// Sequence number of this packet and the newest reliable message received from the other side.
struct LinkHeader {
    uint16_t sequence = 0;
    uint16_t acknowledged = 0;
};

// Content of a reliable message. Players may only send Data, the host passes it on to the others.
struct RosterMessage {
    enum class Kind : uint8_t { Data = 1, PlayerJoined = 2, PlayerLeft = 3 };
    Kind kind = Kind::Data;
    uint8_t player = 0;
    std::string name;                    // PlayerJoined
    EndReason reason = EndReason::Left;  // PlayerLeft
    std::vector<uint8_t> data;           // Data
};

// Any version, the caller compares it: only so a host can tell an older game why it is refused.
[[nodiscard]] std::optional<GameHeader> read_game_header(ByteReader& reader);
[[nodiscard]] std::optional<HostInfo> read_host_info(ByteReader& reader);
[[nodiscard]] std::optional<JoinRequest> read_join(ByteReader& reader);
[[nodiscard]] std::optional<WelcomeInfo> read_welcome(ByteReader& reader);
[[nodiscard]] std::optional<EndReason> read_end_reason(ByteReader& reader);
[[nodiscard]] std::optional<LinkHeader> read_link_header(ByteReader& reader);
[[nodiscard]] std::optional<RosterMessage> read_roster_message(ByteReader& reader);

std::vector<uint8_t> encode_discover(uint64_t nonce);
// The answer carries the version as text only if the question asks for it: 0.6.0 refuses a longer Offer.
std::vector<uint8_t> encode_offer(uint64_t nonce, const HostInfo& info, bool with_version = true);
// The rest of a Discover after the header: does it ask for the version as text?
[[nodiscard]] bool read_discover_wants_version(ByteReader& reader);
std::vector<uint8_t> encode_join(uint64_t nonce, const JoinRequest& request);
std::vector<uint8_t> encode_welcome(uint64_t nonce, const WelcomeInfo& info);
std::vector<uint8_t> encode_refusal(uint64_t nonce, EndReason reason);
std::vector<uint8_t> encode_roster_message(const RosterMessage& message);
std::vector<uint8_t> encode_leave_body(EndReason reason);
std::vector<uint8_t> encode_link_packet(const GameHeader& header, const LinkHeader& link,
                                        const std::vector<uint8_t>& body);

}  // namespace nfsu::net
