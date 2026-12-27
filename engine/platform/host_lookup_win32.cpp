#include <cstring>

#include "platform/host_lookup.h"
#include "platform/udp_address.h"

namespace nfsu {

// gethostbyname and not getaddrinfo: Windows XP has both, but this one needs no newer header.
std::optional<uint32_t> look_up_host(const std::string& name) {
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return std::nullopt;
    std::optional<uint32_t> ip;
#pragma warning(suppress : 4996)  // marked as old
    const hostent* found = gethostbyname(name.c_str());
    if (found && found->h_addrtype == AF_INET && found->h_length == sizeof(uint32_t) && found->h_addr_list[0]) {
        uint32_t address = 0;
        std::memcpy(&address, found->h_addr_list[0], sizeof(address));
        ip = ntohl(address);
    }
    WSACleanup();
    return ip;
}

}  // namespace nfsu
