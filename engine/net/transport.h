#pragma once
// What the game sessions send and receive through: platform/udp_socket.h, or a network in memory in the tests.
#include <optional>
#include <vector>

#include "net/address.h"

namespace nfsu::net {

class DatagramTransport {
public:
    DatagramTransport() = default;
    DatagramTransport(const DatagramTransport&) = delete;
    DatagramTransport& operator=(const DatagramTransport&) = delete;
    DatagramTransport(DatagramTransport&&) = delete;
    DatagramTransport& operator=(DatagramTransport&&) = delete;
    virtual ~DatagramTransport() = default;

    // Like UDP: a datagram that cannot be sent is lost without a report.
    virtual void send(const NetAddress& to, const std::vector<uint8_t>& data) = 0;
    // The next datagram that has arrived, never waits.
    [[nodiscard]] virtual std::optional<Datagram> receive() = 0;
};

}  // namespace nfsu::net
