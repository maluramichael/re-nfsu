#pragma once
// IPv4 addresses and datagrams, shared by the lobby and the game protocol. No system headers.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nfsu::net {

struct NetAddress {
    uint32_t ip = 0;  // IPv4, host byte order
    uint16_t port = 0;
    bool valid() const { return ip != 0 && port != 0; }
};

inline bool operator==(const NetAddress& a, const NetAddress& b) {
    return a.ip == b.ip && a.port == b.port;
}

struct Datagram {
    NetAddress addr;  // sender of a received datagram
    std::vector<uint8_t> data;
};

std::string ip_string(uint32_t ip);
std::string address_string(const NetAddress& addr);
// "a.b.c.d" or "a.b.c.d:port". Names are not looked up.
[[nodiscard]] std::optional<NetAddress> parse_address(std::string_view text, uint16_t default_port);

}  // namespace nfsu::net
