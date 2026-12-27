#pragma once
// A network in memory with a clock of its own, for the tests of the connection and of the race between games.
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "core/xorshift.h"
#include "net/game_protocol.h"
#include "net/transport.h"

namespace nfsu::test {

constexpr net::NetAddress kHostAddress{0xc6336401, net::kDefaultGamePort};

// A network in memory that loses, delays, doubles and swaps datagrams.
struct FakeNetwork {
    double now = 0;
    double loss = 0, delay = 0, jitter = 0, doubled = 0;
    size_t sent = 0;

    void put(const net::NetAddress& from, const net::NetAddress& to, const std::vector<uint8_t>& data) {
        ++sent;
        const int copies = random() < doubled ? 2 : 1;
        for (int i = 0; i < copies; ++i)
            if (random() >= loss) flying.push_back({now + delay + jitter * random(), to, {from, data}});
    }
    std::optional<net::Datagram> take(const net::NetAddress& to) {
        auto best = flying.end();
        for (auto it = flying.begin(); it != flying.end(); ++it)
            if (it->to == to && it->at <= now && (best == flying.end() || it->at < best->at)) best = it;
        if (best == flying.end()) return std::nullopt;
        net::Datagram out = std::move(best->packet);
        flying.erase(best);
        return out;
    }
    double random() { return xorshift_next(seed) / 4294967296.0; }

    struct Flying {
        double at;
        net::NetAddress to;
        net::Datagram packet;
    };
    std::vector<Flying> flying;
    uint32_t seed = 12345;
};

struct FakeSocket final : net::DatagramTransport {
    FakeSocket(FakeNetwork& net, const net::NetAddress& own) : network(net), address(own) {}
    void send(const net::NetAddress& to, const std::vector<uint8_t>& data) override {
        last = data;
        network.put(address, to, data);
    }
    std::optional<net::Datagram> receive() override { return muted ? std::nullopt : network.take(address); }

    bool muted = false;
    std::vector<uint8_t> last;
    FakeNetwork& network;
    net::NetAddress address;
};

}  // namespace nfsu::test
