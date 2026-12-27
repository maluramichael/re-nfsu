#pragma once
// A UDP socket over IPv4 that never waits. udp_socket_win32.cpp (Winsock 2, Windows XP), udp_socket_posix.cpp.
#include <cstdint>
#include <optional>
#include <vector>

#include "net/transport.h"

namespace nfsu {

class UdpSocket final : public net::DatagramTransport {
public:
    // ip 0: every network card. port 0: the system picks a free one. Throws std::runtime_error if the port is taken.
    explicit UdpSocket(const net::NetAddress& bind_to);
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    UdpSocket(UdpSocket&&) = delete;
    UdpSocket& operator=(UdpSocket&&) = delete;
    ~UdpSocket() override;

    uint16_t port() const { return port_; }
    void send(const net::NetAddress& to, const std::vector<uint8_t>& data) override;
    // Drops datagrams above net::kMaxDatagram.
    [[nodiscard]] std::optional<net::Datagram> receive() override;

private:
    uintptr_t socket_ = 0;
    uint16_t port_ = 0;
};

}  // namespace nfsu
