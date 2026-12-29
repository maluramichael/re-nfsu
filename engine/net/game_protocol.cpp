#include "net/game_protocol.h"

#include "net/clean_name.h"

namespace nfsu::net {

namespace {

constexpr uint32_t kMagic = 0x5047464e;  // "NFGP"

ByteWriter start(const GameHeader& header) {
    ByteWriter w;
    w.u32(kMagic);
    w.u16(header.version);
    w.u8(uint8_t(header.type));
    w.u8(header.player);
    w.u64(header.token);
    return w;
}

ByteWriter start(GameMsg type, uint64_t token) {
    GameHeader header;
    header.type = type;
    header.token = token;
    return start(header);
}

bool complete(const ByteReader& reader) {
    return reader.ok() && reader.remaining() == 0;
}

std::string read_name(ByteReader& reader, size_t max_bytes) {
    const std::string name = clean_name(reader.text(), max_bytes);
    return name.empty() ? "NFSU" : name;
}

}  // namespace

const char* end_reason_text(EndReason reason) {
    switch (reason) {
        case EndReason::Left:
            return "left the game";
        case EndReason::HostClosed:
            return "the host closed the game";
        case EndReason::TimedOut:
            return "connection lost";
        case EndReason::Overflow:
            return "connection too slow";
        case EndReason::Full:
            return "the game is full";
        case EndReason::Closed:
            return "the race has started";
        case EndReason::ProtocolVersion:
            return "different version of re-nfsu";
        case EndReason::GameVersion:
            return "different version of the game";
        case EndReason::NoAnswer:
            return "no answer from the host";
    }
    return "?";
}

std::optional<GameHeader> read_game_header(ByteReader& reader) {
    if (reader.u32() != kMagic) return std::nullopt;
    GameHeader header;
    header.version = reader.u16();
    const uint8_t type = reader.u8();
    header.player = reader.u8();
    header.token = reader.u64();
    if (!reader.ok() || type < uint8_t(GameMsg::Discover) || type > uint8_t(GameMsg::Leave)) return std::nullopt;
    if (header.player >= kMaxPlayers) return std::nullopt;
    header.type = GameMsg(type);
    return header;
}

std::optional<HostInfo> read_host_info(ByteReader& reader) {
    HostInfo info;
    info.players = reader.u8();
    info.max_players = reader.u8();
    info.mode = reader.u8();
    const uint8_t open = reader.u8();
    info.game_version = reader.u32();
    info.name = read_name(reader, kMaxSessionNameBytes);
    if (reader.ok() && reader.remaining() > 0) info.version = clean_name(reader.text(), kMaxVersionBytes);
    if (!complete(reader) || open > 1) return std::nullopt;
    if (info.max_players > kMaxPlayers || info.players == 0 || info.players > info.max_players) return std::nullopt;
    info.open = open == 1;
    return info;
}

std::optional<JoinRequest> read_join(ByteReader& reader) {
    JoinRequest request;
    request.game_version = reader.u32();
    request.name = read_name(reader, kMaxPlayerNameBytes);
    if (!reader.ok()) return std::nullopt;  // padding follows
    return request;
}

std::optional<WelcomeInfo> read_welcome(ByteReader& reader) {
    WelcomeInfo info;
    info.token = reader.u64();
    info.player = reader.u8();
    if (!complete(reader) || info.player == kHostPlayer || info.player >= kMaxPlayers) return std::nullopt;
    return info;
}

std::optional<EndReason> read_end_reason(ByteReader& reader) {
    const uint8_t reason = reader.u8();
    if (!complete(reader)) return std::nullopt;
    if (reason < uint8_t(EndReason::Left) || reason > uint8_t(EndReason::NoAnswer)) return std::nullopt;
    return EndReason(reason);
}

std::optional<LinkHeader> read_link_header(ByteReader& reader) {
    LinkHeader link;
    link.sequence = reader.u16();
    link.acknowledged = reader.u16();
    if (!reader.ok()) return std::nullopt;
    return link;
}

std::optional<RosterMessage> read_roster_message(ByteReader& reader) {
    RosterMessage message;
    const uint8_t kind = reader.u8();
    message.player = reader.u8();
    if (!reader.ok() || message.player >= kMaxPlayers) return std::nullopt;
    if (kind < uint8_t(RosterMessage::Kind::Data) || kind > uint8_t(RosterMessage::Kind::PlayerLeft))
        return std::nullopt;
    message.kind = RosterMessage::Kind(kind);
    switch (message.kind) {
        case RosterMessage::Kind::Data:
            message.data = reader.rest();
            return message;
        case RosterMessage::Kind::PlayerJoined:
            message.name = read_name(reader, kMaxPlayerNameBytes);
            if (!complete(reader)) return std::nullopt;
            return message;
        case RosterMessage::Kind::PlayerLeft: {
            const auto reason = read_end_reason(reader);
            if (!reason) return std::nullopt;
            message.reason = *reason;
            return message;
        }
    }
    return std::nullopt;
}

std::vector<uint8_t> encode_discover(uint64_t nonce) {
    ByteWriter w = start(GameMsg::Discover, nonce);
    w.u8(1);  // the answer may carry the version as text, 0.6.0 sends zeros
    w.pad_to(kStrangerPacketBytes);
    return w.take();
}

bool read_discover_wants_version(ByteReader& reader) {
    return reader.u8() == 1 && reader.ok();
}

std::vector<uint8_t> encode_offer(uint64_t nonce, const HostInfo& info, bool with_version) {
    ByteWriter w = start(GameMsg::Offer, nonce);
    w.u8(info.players);
    w.u8(info.max_players);
    w.u8(info.mode);
    w.u8(info.open ? 1 : 0);
    w.u32(info.game_version);
    w.text(clean_name(info.name, kMaxSessionNameBytes));
    if (with_version && !info.version.empty()) w.text(clean_name(info.version, kMaxVersionBytes));
    return w.take();
}

std::vector<uint8_t> encode_join(uint64_t nonce, const JoinRequest& request) {
    ByteWriter w = start(GameMsg::Join, nonce);
    w.u32(request.game_version);
    w.text(clean_name(request.name, kMaxPlayerNameBytes));
    w.pad_to(kStrangerPacketBytes);
    return w.take();
}

std::vector<uint8_t> encode_welcome(uint64_t nonce, const WelcomeInfo& info) {
    ByteWriter w = start(GameMsg::Welcome, nonce);
    w.u64(info.token);
    w.u8(info.player);
    return w.take();
}

std::vector<uint8_t> encode_refusal(uint64_t nonce, EndReason reason) {
    ByteWriter w = start(GameMsg::Refused, nonce);
    w.u8(uint8_t(reason));
    return w.take();
}

std::vector<uint8_t> encode_roster_message(const RosterMessage& message) {
    ByteWriter w;
    w.u8(uint8_t(message.kind));
    w.u8(message.player);
    switch (message.kind) {
        case RosterMessage::Kind::Data:
            w.bytes(message.data);
            break;
        case RosterMessage::Kind::PlayerJoined:
            w.text(clean_name(message.name, kMaxPlayerNameBytes));
            break;
        case RosterMessage::Kind::PlayerLeft:
            w.u8(uint8_t(message.reason));
            break;
    }
    return w.take();
}

std::vector<uint8_t> encode_leave_body(EndReason reason) {
    return {uint8_t(reason)};
}

std::vector<uint8_t> encode_link_packet(const GameHeader& header, const LinkHeader& link,
                                        const std::vector<uint8_t>& body) {
    ByteWriter w = start(header);
    w.u16(link.sequence);
    w.u16(link.acknowledged);
    w.bytes(body);
    return w.take();
}

}  // namespace nfsu::net
