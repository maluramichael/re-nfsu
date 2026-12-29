#include <stdexcept>
#include <utility>

#include "net/random_token.h"
#include "net/session.h"

namespace nfsu::net {

namespace {

constexpr int kMaxPacketsPerUpdate = 256;
// Per second and at once: the host passes on the states of three cars and a few messages.
constexpr double kHostRate = 200, kHostBurst = 400;
constexpr double kJoinRepeat = 0.5;   // seconds between two join requests, our value
constexpr double kJoinTimeout = 10;   // seconds, Speed.exe 1.4, 0x6b62e8
constexpr uint32_t kHostRateKey = 0;  // the limiter counts one sender only

}  // namespace

bool NewestState::accept(uint8_t player, uint16_t sequence) {
    std::optional<uint16_t>& newest = newest_[player];
    // The number starts again at 0 after 65535, so the shorter way round decides.
    if (newest) {
        const auto step = int16_t(uint16_t(sequence - *newest));
        if (step <= 0) return false;
        lost_ += uint64_t(step) - 1;
    }
    newest = sequence;
    return true;
}

GameClient::GameClient(DatagramTransport& transport, const NetAddress& host, JoinRequest request,
                       const LinkTiming& timing)
    : transport_(transport),
      host_(host),
      request_(std::move(request)),
      timing_(timing),
      nonce_(random_token()),
      rate_(kHostRate, kHostBurst, 1) {}

std::vector<SessionEvent> GameClient::update(double now) {
    now_ = now;
    for (int i = 0; i < kMaxPacketsPerUpdate && !ended_; ++i) {
        const auto packet = transport_.receive();
        if (!packet) break;
        receive(*packet);
    }
    if (status() == Status::Joining) keep_joining();
    if (link_ && link_->timed_out(now)) end(EndReason::TimedOut);
    if (link_) link_->send_due(transport_, now);
    return std::exchange(events_, {});
}

void GameClient::keep_joining() {
    if (!first_join_) first_join_ = now_;
    if (now_ - *first_join_ > kJoinTimeout) {
        end(EndReason::NoAnswer);
    } else if (!last_join_ || now_ - *last_join_ >= kJoinRepeat) {
        transport_.send(host_, encode_join(nonce_, request_));
        last_join_ = now_;
    }
}

void GameClient::receive(const Datagram& packet) {
    if (!(packet.addr == host_) || packet.data.size() > kMaxDatagram || !rate_.allow(kHostRateKey, now_)) return;
    ByteReader reader(packet.data.data(), packet.data.size());
    const auto header = read_game_header(reader);
    if (!header) return;
    if (!link_)
        receive_answer(*header, reader);
    else if (header->version == kGameProtocolVersion && header->token == link_->identity().token)
        receive_from_host(*link_, *header, reader);
}

void GameClient::receive_answer(const GameHeader& header, ByteReader& reader) {
    if (header.token != nonce_) return;
    if (header.type == GameMsg::Refused) {
        // Also from a host with another protocol version.
        if (const auto reason = read_end_reason(reader)) end(*reason);
    } else if (header.type == GameMsg::Welcome && header.version == kGameProtocolVersion) {
        const auto welcome = read_welcome(reader);
        if (!welcome) return;
        link_.emplace(Link::Identity{host_, welcome->token, welcome->player}, timing_, now_);
        events_.push_back({SessionEvent::Kind::Connected, welcome->player, EndReason::Left, "", {}});
    }
}

void GameClient::receive_from_host(Link& host, const GameHeader& header, ByteReader& reader) {
    const auto link = read_link_header(reader);
    if (!link) return;
    if (header.type == GameMsg::State) {
        host.received(*link, now_);
        if (!present_[header.player] || !newest_.accept(header.player, link->sequence)) return;
        events_.push_back({SessionEvent::Kind::State, header.player, EndReason::Left, "", reader.rest()});
    } else if (header.type == GameMsg::Reliable) {
        auto message = read_roster_message(reader);
        if (!message) return;
        host.received(*link, now_);
        for (const RosterMessage& m : host.accept_reliable(link->sequence, std::move(*message)))
            receive_roster(host.identity().player, m);
    } else if (header.type == GameMsg::KeepAlive) {
        host.received(*link, now_);
    } else if (header.type == GameMsg::Leave) {
        if (const auto reason = read_end_reason(reader)) end(*reason);
    }
}

void GameClient::receive_roster(uint8_t self, const RosterMessage& message) {
    if (message.player == self) return;
    switch (message.kind) {
        case RosterMessage::Kind::Data:
            events_.push_back({SessionEvent::Kind::Message, message.player, EndReason::Left, "", message.data});
            return;
        case RosterMessage::Kind::PlayerJoined:
            present_[message.player] = true;
            newest_.forget(message.player);
            events_.push_back({SessionEvent::Kind::PlayerJoined, message.player, EndReason::Left, message.name, {}});
            return;
        case RosterMessage::Kind::PlayerLeft:
            present_[message.player] = false;
            events_.push_back({SessionEvent::Kind::PlayerLeft, message.player, message.reason, "", {}});
            return;
    }
}

Traffic GameClient::traffic() const {
    Traffic total;
    if (link_) link_->add_to(total);
    total.lost = newest_.lost();
    return total;
}

std::vector<Datagram> GameClient::signs_of_life() const {
    if (!link_) return {};
    return {link_->sign_of_life()};
}

void GameClient::send_message(const std::vector<uint8_t>& data) {
    if (data.size() > kMaxPayloadBytes) throw std::length_error("GameClient: message too long");
    if (!link_) return;
    const uint8_t self = link_->identity().player;
    if (!link_->queue({RosterMessage::Kind::Data, self, "", EndReason::Left, data})) end(EndReason::Overflow);
}

void GameClient::send_state(const std::vector<uint8_t>& data) {
    if (data.size() > kMaxPayloadBytes) throw std::length_error("GameClient: state too long");
    if (link_) link_->send_state(transport_, link_->identity().player, ++state_sequence_, data);
}

void GameClient::close() {
    if (link_) link_->send_leave(transport_, EndReason::Left);
    link_.reset();
    ended_ = true;
}

void GameClient::end(EndReason reason) {
    link_.reset();
    ended_ = true;
    events_.push_back({SessionEvent::Kind::Ended, 0, reason, "", {}});
}

}  // namespace nfsu::net
