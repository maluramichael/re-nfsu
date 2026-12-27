#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include "platform/host_lookup.h"
#include "platform/udp_address.h"

namespace nfsu {

std::optional<uint32_t> look_up_host(const std::string& name) {
    addrinfo wanted{};
    wanted.ai_family = AF_INET;
    wanted.ai_socktype = SOCK_DGRAM;
    addrinfo* found = nullptr;
    if (::getaddrinfo(name.c_str(), nullptr, &wanted, &found) != 0 || !found) return std::nullopt;
    const net::NetAddress address = from_system(*reinterpret_cast<const sockaddr_in*>(found->ai_addr));
    ::freeaddrinfo(found);
    return address.ip;
}

}  // namespace nfsu
