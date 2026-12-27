#include "net/lan_search.h"

#include <algorithm>

#include "net/random_token.h"

namespace nfsu::net {

namespace {

constexpr double kAskEvery = 1;     // seconds
constexpr double kForgetAfter = 4;  // seconds without an answer
constexpr size_t kMaxHosts = 64;
constexpr int kMaxPacketsPerUpdate = 256;

}  // namespace

LanSearch::LanSearch(DatagramTransport& transport, const NetAddress& target)
    : transport_(transport), target_(target), nonce_(random_token()) {}

const std::vector<LanHost>& LanSearch::update(double now) {
    for (int i = 0; i < kMaxPacketsPerUpdate; ++i) {
        const auto packet = transport_.receive();
        if (!packet) break;
        receive(*packet, now);
    }
    hosts_.erase(std::remove_if(hosts_.begin(), hosts_.end(),
                                [&](const LanHost& h) { return now - h.last_seen > kForgetAfter; }),
                 hosts_.end());
    if (!last_asked_ || now - *last_asked_ >= kAskEvery) {
        transport_.send(target_, encode_discover(nonce_));
        last_asked_ = now;
    }
    return hosts_;
}

void LanSearch::receive(const Datagram& packet, double now) {
    if (packet.data.size() > kMaxDatagram) return;
    ByteReader reader(packet.data.data(), packet.data.size());
    const auto header = read_game_header(reader);
    if (!header || header->type != GameMsg::Offer || header->token != nonce_) return;
    if (header->version != kGameProtocolVersion) return;
    const auto info = read_host_info(reader);
    if (!info) return;
    const auto known =
        std::find_if(hosts_.begin(), hosts_.end(), [&](const LanHost& h) { return h.address == packet.addr; });
    if (known != hosts_.end())
        *known = {packet.addr, *info, now};
    else if (hosts_.size() < kMaxHosts)
        hosts_.push_back({packet.addr, *info, now});
}

}  // namespace nfsu::net
