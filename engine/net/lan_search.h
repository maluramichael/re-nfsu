#pragma once
// Finds hosts on the local network: asks everyone with a broadcast and lists who answers.
#include <optional>
#include <vector>

#include "net/game_protocol.h"
#include "net/transport.h"

namespace nfsu::net {

struct LanHost {
    NetAddress address;
    HostInfo info;
    double last_seen = 0;
};

constexpr NetAddress kLanBroadcast{0xffffffff, kDefaultGamePort};

class LanSearch {
public:
    // The transport must live longer than the search.
    explicit LanSearch(DatagramTransport& transport, const NetAddress& target = kLanBroadcast);

    // Once per frame, now in seconds. Hosts in the order they were found.
    const std::vector<LanHost>& update(double now);

private:
    void receive(const Datagram& packet, double now);

    DatagramTransport& transport_;
    NetAddress target_;
    uint64_t nonce_;
    std::optional<double> last_asked_;
    std::vector<LanHost> hosts_;
};

}  // namespace nfsu::net
