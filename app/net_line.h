#pragma once
// The way to other games: the socket, a bad line on purpose (-net-line) and the lobby server, which has to share the
// port with the race. It stays the same from the list of games to the end of the race.
#include <cstdint>

#include "netrace/bad_line.h"
#include "netrace/lobby_client.h"
#include "platform/udp_socket.h"

namespace nfsu::app {

class NetLine {
public:
    // port 0: any free one. Throws std::runtime_error if it is taken.
    NetLine(uint16_t port, const netrace::LineQuality& quality)
        : socket_({0, port}), bad_(socket_, quality, socket_.port()), lobby_(bad_) {}

    void update(double now) {
        lobby_.update(now);
        bad_.update(now);
    }
    net::DatagramTransport& transport() { return lobby_; }
    // Without the bad line, which only sends in update(): for the time in which nobody calls that.
    net::DatagramTransport& direct() { return socket_; }
    netrace::LobbyClient& lobby() { return lobby_; }
    uint16_t port() const { return socket_.port(); }

private:
    UdpSocket socket_;
    netrace::BadLine bad_;
    netrace::LobbyClient lobby_;
};

}  // namespace nfsu::app
