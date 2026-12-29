#include "net/lobby_protocol.h"

#include <algorithm>
#include <cstring>

namespace nfsu::net {

namespace {

constexpr char kMagic[4] = {'N', 'F', 'L', 'B'};

ByteWriter start(LobbyMsg type, uint32_t nonce) {
    ByteWriter w;
    for (const char c : kMagic) w.u8(uint8_t(c));
    w.u16(kLobbyVersion);
    w.u8(uint8_t(type));
    w.u8(0);
    w.u32(nonce);
    return w;
}

}  // namespace

const char* lobby_msg_name(LobbyMsg type) {
    switch (type) {
        case LobbyMsg::Register:
            return "Register";
        case LobbyMsg::Registered:
            return "Registered";
        case LobbyMsg::Unregister:
            return "Unregister";
        case LobbyMsg::List:
            return "List";
        case LobbyMsg::Listing:
            return "Listing";
        case LobbyMsg::Join:
            return "Join";
        case LobbyMsg::JoinInfo:
            return "JoinInfo";
        case LobbyMsg::Introduce:
            return "Introduce";
        case LobbyMsg::Refused:
            return "Refused";
    }
    return "?";
}

const char* lobby_refuse_text(LobbyRefuse reason) {
    switch (reason) {
        case LobbyRefuse::Full:
            return "Lobby voll";
        case LobbyRefuse::PerAddress:
            return "zu viele Sitzungen von dieser Adresse";
        case LobbyRefuse::Version:
            return "Protokollversion passt nicht";
        case LobbyRefuse::BadRequest:
            return "Anfrage abgelehnt";
    }
    return "?";
}

bool is_lobby_packet(const uint8_t* data, size_t size) {
    return size >= kLobbyHeaderSize && std::memcmp(data, kMagic, sizeof(kMagic)) == 0;
}

bool read_lobby_header(ByteReader& reader, LobbyHeader* header, uint16_t* version) {
    for (const char c : kMagic)
        if (reader.u8() != uint8_t(c)) return false;
    const uint16_t found = reader.u16();
    header->type = LobbyMsg(reader.u8());
    reader.u8();
    header->nonce = reader.u32();
    if (version) *version = found;
    return reader.ok() && found == kLobbyVersion;
}

std::vector<uint8_t> encode_register(uint32_t nonce, const SessionInfo& info) {
    ByteWriter w = start(LobbyMsg::Register, nonce);
    w.u64(info.key);
    w.u8(info.players);
    w.u8(info.max_players);
    w.u8(info.mode);
    w.u32(info.game_version);
    w.text(info.name);
    // Appended, 0.6.0 does not read so far: whether the race runs, then the version as text. A waiting room without
    // a text stays the packet of 0.6.0.
    if (info.running || !info.version.empty()) w.u8(info.running ? 1 : 0);
    if (!info.version.empty()) w.text(info.version);
    return w.take();
}

bool decode_register(ByteReader& reader, SessionInfo* info) {
    info->key = reader.u64();
    info->players = reader.u8();
    info->max_players = reader.u8();
    info->mode = reader.u8();
    info->game_version = reader.u32();
    info->name = reader.text();
    info->running = reader.ok() && reader.remaining() > 0 && reader.u8() != 0;
    info->version = reader.ok() && reader.remaining() > 0 ? reader.text() : std::string();
    return reader.ok();
}

std::vector<uint8_t> encode_registered(uint32_t nonce, const RegisteredMsg& msg) {
    ByteWriter w = start(LobbyMsg::Registered, nonce);
    w.u32(msg.id);
    w.u16(msg.refresh_seconds);
    w.u32(msg.seen_ip);
    w.u16(msg.seen_port);
    if (msg.hides_running) w.u8(1);  // appended, 0.6.0 does not read so far
    return w.take();
}

bool decode_registered(ByteReader& reader, RegisteredMsg* msg) {
    msg->id = reader.u32();
    msg->refresh_seconds = reader.u16();
    msg->seen_ip = reader.u32();
    msg->seen_port = reader.u16();
    msg->hides_running = reader.ok() && reader.remaining() > 0 && reader.u8() != 0;
    return reader.ok();
}

std::vector<uint8_t> encode_unregister(uint32_t nonce, uint64_t key) {
    ByteWriter w = start(LobbyMsg::Unregister, nonce);
    w.u64(key);
    return w.take();
}

std::vector<uint8_t> encode_list(uint32_t nonce, uint16_t page) {
    ByteWriter w = start(LobbyMsg::List, nonce);
    w.u16(page);
    w.pad_to(kListRequestBytes);
    return w.take();
}

std::vector<uint8_t> encode_listing(uint32_t nonce, const ListingMsg& msg) {
    ByteWriter w = start(LobbyMsg::Listing, nonce);
    w.u16(msg.page);
    w.u16(msg.pages);
    w.u16(msg.total);
    w.u8(uint8_t(msg.entries.size()));
    for (const ListingEntry& e : msg.entries) {
        w.u32(e.id);
        w.u32(e.ip);
        w.u16(e.port);
        w.u8(e.players);
        w.u8(e.max_players);
        w.u8(e.mode);
        w.u32(e.game_version);
        w.u16(e.age_seconds);
        w.text(e.name);
    }
    // After all entries, so that 0.6.0 reads them as before.
    if (std::any_of(msg.entries.begin(), msg.entries.end(), [](const ListingEntry& e) { return !e.version.empty(); }))
        for (const ListingEntry& e : msg.entries) w.text(e.version);
    return w.take();
}

bool decode_listing(ByteReader& reader, ListingMsg* msg) {
    msg->page = reader.u16();
    msg->pages = reader.u16();
    msg->total = reader.u16();
    const size_t count = reader.u8();
    msg->entries.clear();
    for (size_t i = 0; i < count && reader.ok(); ++i) {
        ListingEntry e;
        e.id = reader.u32();
        e.ip = reader.u32();
        e.port = reader.u16();
        e.players = reader.u8();
        e.max_players = reader.u8();
        e.mode = reader.u8();
        e.game_version = reader.u32();
        e.age_seconds = reader.u16();
        e.name = reader.text();
        msg->entries.push_back(std::move(e));
    }
    if (reader.ok() && reader.remaining() > 0)
        for (ListingEntry& e : msg->entries) e.version = reader.text();
    return reader.ok();
}

std::vector<uint8_t> encode_join(uint32_t nonce, uint32_t id) {
    ByteWriter w = start(LobbyMsg::Join, nonce);
    w.u32(id);
    return w.take();
}

std::vector<uint8_t> encode_address_msg(LobbyMsg type, uint32_t nonce, const AddressMsg& msg) {
    ByteWriter w = start(type, nonce);
    w.u32(msg.id);
    w.u32(msg.ip);
    w.u16(msg.port);
    return w.take();
}

bool decode_address_msg(ByteReader& reader, AddressMsg* msg) {
    msg->id = reader.u32();
    msg->ip = reader.u32();
    msg->port = reader.u16();
    return reader.ok();
}

std::vector<uint8_t> encode_refused(uint32_t nonce, LobbyRefuse reason) {
    ByteWriter w = start(LobbyMsg::Refused, nonce);
    w.u8(uint8_t(reason));
    return w.take();
}

}  // namespace nfsu::net
