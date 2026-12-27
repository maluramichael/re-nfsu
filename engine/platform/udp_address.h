#pragma once
// Address of the socket functions, for udp_socket_win32.cpp and udp_socket_posix.cpp only.
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#endif

#include "net/address.h"

namespace nfsu {

inline sockaddr_in to_system(const net::NetAddress& addr) {
    sockaddr_in out{};
    out.sin_family = AF_INET;
    out.sin_addr.s_addr = htonl(addr.ip);
    out.sin_port = htons(addr.port);
    return out;
}

inline net::NetAddress from_system(const sockaddr_in& addr) {
    return {ntohl(addr.sin_addr.s_addr), ntohs(addr.sin_port)};
}

}  // namespace nfsu
