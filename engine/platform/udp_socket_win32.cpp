#include <array>
#include <stdexcept>
#include <string>

#include "net/lobby_protocol.h"
#include "platform/udp_address.h"
#include "platform/udp_socket.h"

// Only functions Windows XP has.
namespace nfsu {

namespace {

constexpr int kMaxDropped = 16;  // useless datagrams in one call, so a flood does not hold it up

[[noreturn]] void fail(const char* what, int error) {
    throw std::runtime_error(std::string("UDP socket: ") + what + ": error " + std::to_string(error));
}

// Ends Winsock and the socket when the constructor fails half way.
[[noreturn]] void give_up(SOCKET s, const char* what) {
    const int error = WSAGetLastError();
    if (s != INVALID_SOCKET) closesocket(s);
    WSACleanup();
    fail(what, error);
}

}  // namespace

UdpSocket::UdpSocket(const net::NetAddress& bind_to) {
    WSADATA data;
    const int started = WSAStartup(MAKEWORD(2, 2), &data);  // Winsock counts the calls
    if (started != 0) fail("WSAStartup", started);
    const SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) give_up(s, "socket");
    const BOOL on = TRUE;
    if (setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&on), sizeof(on)) != 0)
        give_up(s, "broadcast");
    u_long non_blocking = 1;
    if (ioctlsocket(s, FIONBIO, &non_blocking) != 0) give_up(s, "non-blocking");
    sockaddr_in addr = to_system(bind_to);
    if (::bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) give_up(s, "bind");
    int size = sizeof(addr);
    if (getsockname(s, reinterpret_cast<sockaddr*>(&addr), &size) != 0) give_up(s, "getsockname");
    port_ = ntohs(addr.sin_port);
    socket_ = s;
}

UdpSocket::~UdpSocket() {
    closesocket(socket_);
    WSACleanup();
}

void UdpSocket::send(const net::NetAddress& to, const std::vector<uint8_t>& data) {
    const sockaddr_in addr = to_system(to);
    // An error is a lost datagram, the sessions repeat what matters.
    ::sendto(socket_, reinterpret_cast<const char*>(data.data()), int(data.size()), 0,
             reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
}

std::optional<net::Datagram> UdpSocket::receive() {
    std::array<uint8_t, net::kMaxDatagram> buffer{};
    for (int tries = 0; tries < kMaxDropped; ++tries) {
        sockaddr_in from{};
        int size = sizeof(from);
        const int n = ::recvfrom(socket_, reinterpret_cast<char*>(buffer.data()), int(buffer.size()), 0,
                                 reinterpret_cast<sockaddr*>(&from), &size);
        if (n < 0) {
            // WSAECONNRESET: an earlier datagram found nobody, that says nothing about the next one.
            // WSAEMSGSIZE: longer than our packets, dropped.
            const int error = WSAGetLastError();
            if (error == WSAECONNRESET || error == WSAEMSGSIZE) continue;
            return std::nullopt;
        }
        return net::Datagram{from_system(from), {buffer.data(), buffer.data() + n}};
    }
    return std::nullopt;
}

}  // namespace nfsu
