#include <algorithm>
#include <stdexcept>
#include <utility>

#include "net/clean_name.h"
#include "net/random_token.h"
#include "net/session.h"

namespace nfsu::net {

namespace {

// A flood of packets must not hold up the frame.
constexpr int kMaxPacketsPerUpdate = 256;
// Packets per second and at once. A player sends 10 states per second (Speed.exe 1.4, 0x6f3d8c) and a few messages.
constexpr double kStrangerRate = 10, kStrangerBurst = 20;
constexpr double kPlayerRate = 100, kPlayerBurst = 200;
constexpr size_t kMaxStrangers = 256;
// A player who does not answer the welcome gives the slot back after this time, in seconds.
constexpr double kConfirmTime = 5;

}  // namespace

GameHost::GameHost(DatagramTransport& transport, HostInfo info, const std::string& player_name,
                   const LinkTiming& timing)
    : transport_(transport),
      info_(std::move(info)),
      name_(clean_name(player_name, kMaxPlayerNameBytes)),
      timing_(timing),
      stranger_rate_(kStrangerRate, kStrangerBurst, kMaxStrangers),
      player_rate_(kPlayerRate, kPlayerBurst, kMaxPlayers) {
    info_.max_players = std::clamp<uint8_t>(info_.max_players, 1, kMaxPlayers);
    info_.players = 1;
}

std::vector<SessionEvent> GameHost::update(double now) {
    now_ = now;
    for (int i = 0; i < kMaxPacketsPerUpdate; ++i) {
        const auto packet = transport_.receive();
        if (!packet) break;
        receive(*packet);
    }
    for (Player& p : players_) {
        if (p.ended) continue;
        if (p.link.timed_out(now) || (!p.confirmed && now - p.joined_at > kConfirmTime)) p.ended = EndReason::TimedOut;
    }
    remove_ended();
    for (Player& p : players_)
        if (p.confirmed) p.link.send_due(transport_, now);
    return std::exchange(events_, {});
}

void GameHost::receive(const Datagram& packet) {
    if (packet.data.size() > kMaxDatagram) return;
    ByteReader reader(packet.data.data(), packet.data.size());
    const auto header = read_game_header(reader);
    if (!header) return;
    const auto player = std::find_if(players_.begin(), players_.end(), [&](const Player& p) {
        return p.link.identity().token == header->token && p.link.identity().remote == packet.addr;
    });
    if (player == players_.end())
        answer_stranger(packet, *header, reader);
    else if (header->version == kGameProtocolVersion)
        receive_from(*player, *header, reader);
}

void GameHost::answer_stranger(const Datagram& packet, const GameHeader& header, ByteReader& reader) {
    if (header.type != GameMsg::Discover && header.type != GameMsg::Join) return;
    if (packet.data.size() < kStrangerPacketBytes || !stranger_rate_.allow(packet.addr.ip, now_)) return;
    if (header.version != kGameProtocolVersion) {
        transport_.send(packet.addr, encode_refusal(header.token, EndReason::ProtocolVersion));
    } else if (header.type == GameMsg::Discover) {
        transport_.send(packet.addr, encode_offer(header.token, info_, read_discover_wants_version(reader)));
    } else if (const auto request = read_join(reader)) {
        answer_join(packet.addr, header.token, *request);
    }
}

std::optional<EndReason> GameHost::refusal(const JoinRequest& request) const {
    if (request.game_version != info_.game_version) return EndReason::GameVersion;
    if (!info_.open) return EndReason::Closed;
    return std::nullopt;
}

std::optional<uint8_t> GameHost::free_number() const {
    for (uint8_t number = kHostPlayer + 1; number < info_.max_players; ++number)
        if (std::none_of(players_.begin(), players_.end(), [&](const Player& p) { return p.number == number; }))
            return number;
    return std::nullopt;
}

void GameHost::answer_join(const NetAddress& from, uint64_t nonce, const JoinRequest& request) {
    for (const Player& p : players_) {
        if (p.join_nonce != nonce || !(p.link.identity().remote == from)) continue;
        // Asked again: our welcome was lost.
        transport_.send(from, encode_welcome(nonce, {p.link.identity().token, p.number}));
        return;
    }
    const auto number = free_number();
    const auto reason = refusal(request);
    if (reason || !number) {
        transport_.send(from, encode_refusal(nonce, reason.value_or(EndReason::Full)));
        return;
    }
    const uint64_t token = random_token();
    players_.push_back(
        {Link({from, token, kHostPlayer}, timing_, now_), *number, nonce, request.name, now_, false, {}});
    transport_.send(from, encode_welcome(nonce, {token, *number}));
}

void GameHost::receive_from(Player& player, const GameHeader& header, ByteReader& reader) {
    if (player.ended || header.player != player.number || !player_rate_.allow(player.number, now_)) return;
    const auto link = read_link_header(reader);
    if (!link) return;
    if (header.type == GameMsg::KeepAlive || header.type == GameMsg::State || header.type == GameMsg::Reliable ||
        header.type == GameMsg::Leave) {
        player.link.received(*link, now_);
        if (!player.confirmed) confirm(player);
    }
    if (header.type == GameMsg::Leave) {
        player.ended = EndReason::Left;
    } else if (header.type == GameMsg::State) {
        if (!newest_.accept(player.number, link->sequence)) return;
        const std::vector<uint8_t> data = reader.rest();
        send_state_to_others(player.number, link->sequence, data);
        events_.push_back({SessionEvent::Kind::State, player.number, EndReason::Left, "", data});
    } else if (header.type == GameMsg::Reliable) {
        auto message = read_roster_message(reader);
        if (!message || message->kind != RosterMessage::Kind::Data || message->player != player.number) return;
        for (const RosterMessage& m : player.link.accept_reliable(link->sequence, std::move(*message))) {
            queue_for_others(player.number, m);
            events_.push_back({SessionEvent::Kind::Message, player.number, EndReason::Left, "", m.data});
        }
    }
}

void GameHost::confirm(Player& player) {
    player.confirmed = true;
    ++info_.players;
    newest_.forget(player.number);
    queue(player, {RosterMessage::Kind::PlayerJoined, kHostPlayer, name_, EndReason::Left, {}});
    for (const Player& other : players_)
        if (other.confirmed && !other.ended && other.number != player.number)
            queue(player, {RosterMessage::Kind::PlayerJoined, other.number, other.name, EndReason::Left, {}});
    queue_for_others(player.number,
                     {RosterMessage::Kind::PlayerJoined, player.number, player.name, EndReason::Left, {}});
    events_.push_back({SessionEvent::Kind::PlayerJoined, player.number, EndReason::Left, player.name, {}});
}

void GameHost::remove_ended() {
    // From the start each time: telling the others can end one of them too.
    for (;;) {
        const auto it = std::find_if(players_.begin(), players_.end(), [](const Player& p) { return !!p.ended; });
        if (it == players_.end()) return;
        const uint8_t number = it->number;
        const EndReason reason = it->ended.value_or(EndReason::Left);
        const bool confirmed = it->confirmed;
        if (reason != EndReason::Left) it->link.send_leave(transport_, reason);
        players_.erase(it);
        if (!confirmed) continue;
        --info_.players;
        queue_for_others(number, {RosterMessage::Kind::PlayerLeft, number, "", reason, {}});
        events_.push_back({SessionEvent::Kind::PlayerLeft, number, reason, "", {}});
    }
}

void GameHost::queue(Player& player, const RosterMessage& message) {
    if (!player.link.queue(message)) player.ended = EndReason::Overflow;
}

void GameHost::queue_for_others(uint8_t from, const RosterMessage& message) {
    for (Player& p : players_)
        if (p.confirmed && !p.ended && p.number != from) queue(p, message);
}

void GameHost::send_state_to_others(uint8_t from, uint16_t sequence, const std::vector<uint8_t>& data) {
    for (Player& p : players_)
        if (p.confirmed && !p.ended && p.number != from) p.link.send_state(transport_, from, sequence, data);
}

Traffic GameHost::traffic() const {
    Traffic total;
    for (const Player& p : players_) p.link.add_to(total);
    total.lost = newest_.lost();
    return total;
}

std::vector<Datagram> GameHost::signs_of_life() const {
    std::vector<Datagram> packets;
    for (const Player& p : players_)
        if (p.confirmed && !p.ended) packets.push_back(p.link.sign_of_life());
    return packets;
}

void GameHost::send_message(const std::vector<uint8_t>& data) {
    if (data.size() > kMaxPayloadBytes) throw std::length_error("GameHost: message too long");
    queue_for_others(kHostPlayer, {RosterMessage::Kind::Data, kHostPlayer, "", EndReason::Left, data});
}

void GameHost::send_state(const std::vector<uint8_t>& data) {
    if (data.size() > kMaxPayloadBytes) throw std::length_error("GameHost: state too long");
    send_state_to_others(kHostPlayer, ++state_sequence_, data);
}

void GameHost::close() {
    for (Player& p : players_) p.link.send_leave(transport_, EndReason::HostClosed);
    players_.clear();
    info_.players = 1;
    info_.open = false;
}

}  // namespace nfsu::net
