#pragma once
// nfsu-Lobby als Adapter auf den gemeinsamen Kern (re/lobby.h). Pakete unverändert (NFLB v1).
#include <cstdint>
#include <string>
#include <vector>

#include "net/lobby_protocol.h"
#include "re/lobby.h"
#include "re/lobby_server.h"

namespace nfsu::net {

struct NetAddress {
    uint32_t ip = 0;  // IPv4, Host-Byte-Reihenfolge
    uint16_t port = 0;
    bool valid() const { return ip != 0 && port != 0; }
};

struct Datagram {
    NetAddress addr;
    std::vector<uint8_t> data;
};

std::string ip_string(uint32_t ip);
std::string address_string(const NetAddress& addr);

struct LobbyProtocol {
    using Address = NetAddress;
    using Datagram = ::nfsu::net::Datagram;
    using Info = SessionInfo;
    static constexpr size_t kMaxDatagram = ::nfsu::net::kMaxDatagram;
    static constexpr size_t kPageSize = kListPageSize;
    static bool accepts(const uint8_t* data, size_t n) { return is_lobby_packet(data, n); }
    static re::lobby::Parsed<Info> parse(const uint8_t* data, size_t n);
    static std::vector<uint8_t> registered(uint32_t nonce, uint32_t id, uint16_t refresh, const Address& seen);
    static std::vector<uint8_t> refused(uint32_t nonce, re::lobby::Refuse why);
    static std::vector<uint8_t> listing(uint32_t nonce, uint16_t page, uint16_t pages, uint16_t total,
                                        const std::vector<re::lobby::Listed<LobbyProtocol>>& entries);
    static std::vector<uint8_t> join_info(uint32_t nonce, uint32_t id, const Address* host);
    static std::vector<uint8_t> introduce(uint32_t id, const Address& player);
    static std::vector<uint8_t> health_request(uint32_t nonce) { return encode_list(nonce, 0); }
    static bool health_reply(const uint8_t* data, size_t n, uint32_t nonce);
    // Felder eines Hosts in GET /hosts des HTTP-Ports: Name, Rennart, Spielerzahl, keine Adresse und kein Schlüssel.
    static void describe(const Info& info, std::vector<re::lobby::HostField>* out);
};

using LobbyConfig = re::lobby::Config;
using LobbyStats = re::lobby::Stats;
using LobbySession = re::lobby::Session<LobbyProtocol>;
using RateLimiter = re::lobby::RateLimiter;
using LobbyRegistry = re::lobby::Registry<LobbyProtocol>;

}  // namespace nfsu::net
