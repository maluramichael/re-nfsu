#include "net/link.h"

#include <cstddef>
#include <utility>

namespace nfsu::net {

namespace {

constexpr size_t kMaxPending = 256;
// Leave is not repeated, so it goes out more than once. If all are lost, the timeout notices.
constexpr int kLeaveCopies = 3;

}  // namespace

Link::Link(const Identity& identity, const LinkTiming& timing, double now)
    : identity_(identity), timing_(timing), last_sent_(now), last_received_(now) {}

bool Link::queue(const RosterMessage& message) {
    if (pending_.size() >= kMaxPending) return false;
    pending_.push_back({next_sequence_++, encode_roster_message(message), std::nullopt});
    return true;
}

void Link::send(DatagramTransport& transport, const GameHeader& header, uint16_t sequence,
                const std::vector<uint8_t>& body) {
    transport.send(identity_.remote, encode_link_packet(header, {sequence, last_accepted_}, body));
    confirmation_due_ = false;
    sent_since_check_ = true;
    ++sent_;
}

void Link::send_own(DatagramTransport& transport, GameMsg type, uint16_t sequence, const std::vector<uint8_t>& body) {
    send(transport, {kGameProtocolVersion, type, identity_.player, identity_.token}, sequence, body);
}

void Link::send_state(DatagramTransport& transport, uint8_t player, uint16_t sequence,
                      const std::vector<uint8_t>& data) {
    send(transport, {kGameProtocolVersion, GameMsg::State, player, identity_.token}, sequence, data);
}

void Link::send_leave(DatagramTransport& transport, EndReason reason) {
    for (int i = 0; i < kLeaveCopies; ++i) send_own(transport, GameMsg::Leave, 0, encode_leave_body(reason));
}

void Link::send_due(DatagramTransport& transport, double now) {
    for (Pending& p : pending_) {
        if (p.sent_at && now - *p.sent_at < timing_.resend) continue;
        send_own(transport, GameMsg::Reliable, p.sequence, p.body);
        p.sent_at = now;
    }
    if (sent_since_check_) last_sent_ = now;
    if (confirmation_due_ || now - last_sent_ >= timing_.keep_alive) {
        send_own(transport, GameMsg::KeepAlive, 0, {});
        last_sent_ = now;
    }
    sent_since_check_ = false;
}

Datagram Link::sign_of_life() const {
    const GameHeader header{kGameProtocolVersion, GameMsg::KeepAlive, identity_.player, identity_.token};
    return {identity_.remote, encode_link_packet(header, {0, last_accepted_}, {})};
}

void Link::received(const LinkHeader& link, double now) {
    last_received_ = now;
    ++received_;
    // Only a number that is really waiting counts, so a wrong one confirms nothing.
    size_t confirmed = 0;
    for (size_t i = 0; i < pending_.size() && pending_[i].sent_at; ++i)
        if (pending_[i].sequence == link.acknowledged) confirmed = i + 1;
    pending_.erase(pending_.begin(), pending_.begin() + std::ptrdiff_t(confirmed));
}

std::vector<RosterMessage> Link::accept_reliable(uint16_t sequence, RosterMessage message) {
    confirmation_due_ = true;  // also for a repeated one: our confirmation was lost
    // The other side never has more than kMaxPending on the way, anything else is old or wrong.
    const auto ahead = uint16_t(sequence - last_accepted_);
    if (ahead == 0 || ahead > kMaxPending) return {};
    early_.emplace(sequence, std::move(message));
    std::vector<RosterMessage> ready;
    for (auto next = early_.find(uint16_t(last_accepted_ + 1)); next != early_.end();
         next = early_.find(uint16_t(last_accepted_ + 1))) {
        ready.push_back(std::move(next->second));
        early_.erase(next);
        ++last_accepted_;
    }
    return ready;
}

}  // namespace nfsu::net
