#include "net/lobby.h"

namespace nfsu::net {

std::string ip_string(uint32_t ip) {
    return std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) + "." + std::to_string((ip >> 8) & 255) +
           "." + std::to_string(ip & 255);
}

std::string address_string(const NetAddress& addr) {
    return ip_string(addr.ip) + ":" + std::to_string(addr.port);
}

namespace {

std::string clean_name(const std::string& raw) {
    std::string out;
    for (const char c : raw) {
        const auto b = static_cast<unsigned char>(c);
        if (b >= 0x20 && b < 0x7f) out.push_back(c);
        if (out.size() >= kMaxSessionNameBytes) break;
    }
    return out;
}

}  // namespace

re::lobby::Parsed<SessionInfo> LobbyProtocol::parse(const uint8_t* data, size_t n) {
    re::lobby::Parsed<SessionInfo> p;
    ByteReader r(data, n);
    LobbyHeader h;
    uint16_t version = 0;
    if (!read_lobby_header(r, &h, &version)) {
        if (version != kLobbyVersion) p.kind = re::lobby::Kind::WrongVersion;  // nonce 0, kürzer als jede Anfrage
        return p;
    }
    p.nonce = h.nonce;
    switch (h.type) {
        case LobbyMsg::Register:
            if (!decode_register(r, &p.info)) return p;
            p.info.name = clean_name(p.info.name);
            if (p.info.name.empty()) p.info.name = "NFSU";
            p.kind = re::lobby::Kind::Register;
            return p;
        case LobbyMsg::Unregister:
            p.key = r.u64();
            if (r.ok()) p.kind = re::lobby::Kind::Unregister;
            return p;
        case LobbyMsg::List:
            p.page = r.u16();
            if (r.ok() && n >= kListRequestBytes) p.kind = re::lobby::Kind::List;
            return p;
        case LobbyMsg::Join:
            p.id = r.u32();
            if (r.ok()) p.kind = re::lobby::Kind::Join;
            return p;
        default:
            return p;
    }
}

std::vector<uint8_t> LobbyProtocol::registered(uint32_t nonce, uint32_t id, uint16_t refresh, const Address& seen) {
    RegisteredMsg m;
    m.id = id;
    m.refresh_seconds = refresh;
    m.seen_ip = seen.ip;
    m.seen_port = seen.port;
    return encode_registered(nonce, m);
}

std::vector<uint8_t> LobbyProtocol::refused(uint32_t nonce, re::lobby::Refuse why) {
    switch (why) {
        case re::lobby::Refuse::Full:
            return encode_refused(nonce, LobbyRefuse::Full);
        case re::lobby::Refuse::PerAddress:
            return encode_refused(nonce, LobbyRefuse::PerAddress);
        case re::lobby::Refuse::Version:
            return encode_refused(nonce, LobbyRefuse::Version);
        case re::lobby::Refuse::BadRequest:
            break;
    }
    return encode_refused(nonce, LobbyRefuse::BadRequest);
}

// NOLINTNEXTLINE(readability-function-size): die fünf Parameter gibt die Schnittstelle des Lobby-Kerns vor (re/lobby.h)
std::vector<uint8_t> LobbyProtocol::listing(uint32_t nonce, uint16_t page, uint16_t pages, uint16_t total,
                                            const std::vector<re::lobby::Listed<LobbyProtocol>>& entries) {
    ListingMsg msg;
    msg.page = page;
    msg.pages = pages;
    msg.total = total;
    for (const auto& l : entries) {
        const LobbySession& s = *l.session;
        ListingEntry e;
        e.id = s.id;
        e.ip = s.host.ip;
        e.port = s.host.port;
        e.players = s.info.players;
        e.max_players = s.info.max_players;
        e.mode = s.info.mode;
        e.game_version = s.info.game_version;
        e.age_seconds = l.age_seconds;
        e.name = s.info.name;
        msg.entries.push_back(std::move(e));
    }
    return encode_listing(nonce, msg);
}

std::vector<uint8_t> LobbyProtocol::join_info(uint32_t nonce, uint32_t id, const Address* host) {
    AddressMsg m;
    m.id = id;
    if (host) {
        m.ip = host->ip;
        m.port = host->port;
    }
    return encode_address_msg(LobbyMsg::JoinInfo, nonce, m);
}

std::vector<uint8_t> LobbyProtocol::introduce(uint32_t id, const Address& player) {
    AddressMsg m;
    m.id = id;
    m.ip = player.ip;
    m.port = player.port;
    return encode_address_msg(LobbyMsg::Introduce, 0, m);
}

void LobbyProtocol::describe(const Info& info, std::vector<re::lobby::HostField>* out) {
    out->push_back(re::lobby::HostField::Text("name", info.name));
    out->push_back(re::lobby::HostField::Number("mode", info.mode));
    out->push_back(re::lobby::HostField::Number("players", info.players));
    out->push_back(re::lobby::HostField::Number("max_players", info.max_players));
}

bool LobbyProtocol::health_reply(const uint8_t* data, size_t n, uint32_t nonce) {
    ByteReader r(data, n);
    LobbyHeader h;
    return read_lobby_header(r, &h) && h.type == LobbyMsg::Listing && h.nonce == nonce;
}

}  // namespace nfsu::net
