#include "netrace/net_game.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace nfsu::netrace {
namespace {

// Speed.exe 1.4, 0x5469aa: from the last player who is ready to the start signal, plus four times the longest latency.
constexpr double kStartPause = 2.0 + 0.25;  // s, 0x6ccc00 and 0x6cc90c
constexpr uint32_t kStartPerLatency = 4;    // 0x6cce00
constexpr double kSilent = 3.0;             // s without a state, then the latency counts as unknown

}  // namespace

NetGame::NetGame(net::DatagramTransport& transport, const HostSettings& settings, CarDescription car)
    : self_(net::kHostPlayer), own_car_(std::move(car)) {
    host_.emplace(transport, settings.info, settings.player_name);
    joined(net::kHostPlayer, settings.player_name, &own_car_);
}

NetGame::NetGame(net::DatagramTransport& transport, const net::NetAddress& host, const net::JoinRequest& request,
                 CarDescription car)
    : own_car_(std::move(car)) {
    client_.emplace(transport, host, request);
}

void NetGame::update(double now) {
    now_ = now;
    if (!started_) epoch_ = now;
    started_ = true;
    if (host_)
        for (const net::SessionEvent& e : host_->update(now)) handle(e);
    if (client_)
        for (const net::SessionEvent& e : client_->update(now)) handle(e);
    if (ended_ || !self_) return;
    if (host_) {
        start_when_loaded();
    } else {
        send_loaded_when_ready();
    }
    if (!last_state_ || now - *last_state_ >= kStateInterval) send_state();
}

size_t NetGame::player_count() const {
    return static_cast<size_t>(std::count_if(players_.begin(), players_.end(),
                                             [](const std::optional<NetPlayer>& p) { return p && !p->gone; }));
}

std::optional<double> NetGame::round_trip_ms(size_t i) const {
    const bool linked = host_ ? i != net::kHostPlayer : i == net::kHostPlayer;
    const std::optional<NetPlayer>& p = players_.at(i);
    if (!linked || !p || p->gone || to_seconds(ticks() - last_received_.at(i)) > kSilent) return std::nullopt;
    const uint32_t one_way = host_ ? p->latency : clock_.newest_latency();
    if (one_way == 0) return std::nullopt;
    return to_seconds(one_way) * 2000;
}

net::Traffic NetGame::traffic() const {
    if (host_) return host_->traffic();
    return client_ ? client_->traffic() : net::Traffic{};
}

std::vector<net::Datagram> NetGame::signs_of_life() const {
    if (host_) return host_->signs_of_life();
    return client_ ? client_->signs_of_life() : std::vector<net::Datagram>{};
}

void NetGame::handle(const net::SessionEvent& event) {
    using Kind = net::SessionEvent::Kind;
    switch (event.kind) {
        case Kind::Connected:
            self_ = event.player;
            send(own_car_);
            break;
        case Kind::Ended:
            ended_ = event.reason;
            break;
        case Kind::PlayerJoined:
            joined(event.player, event.name);
            break;
        case Kind::PlayerLeft:
            if (plan_ && event.reason != net::EndReason::Left) lost_a_player_ = true;
            left(event.player);
            break;
        case Kind::Message:
            if (const std::optional<Message> m = decode(event.data)) handle_message(event.player, *m);
            break;
        case Kind::State:
            if (const std::optional<StatePacket> s = decode_state(event.data)) handle_state(event.player, *s);
            break;
    }
}

void NetGame::joined(uint8_t player, const std::string& name, const CarDescription* car) {
    if (plan_) return;  // too late for this race
    NetPlayer& p = players_.at(player).emplace();
    p.name = name;
    if (car) p.car = *car;
    p.described = car != nullptr;
    last_sent_.at(player) = 0;
}

void NetGame::left(uint8_t player) {
    std::optional<NetPlayer>& p = players_.at(player);
    if (plan_ && p) {
        p->gone = true;  // his car is part of the race
    } else {
        p.reset();
    }
}

void NetGame::handle_message(uint8_t player, const Message& message) {
    if (host_) {
        from_player(player, message);
    } else if (player == net::kHostPlayer) {
        from_host(message);
    }
}

void NetGame::from_player(uint8_t player, const Message& message) {
    std::optional<NetPlayer>& p = players_.at(player);
    if (!p) return;
    if (const auto* car = std::get_if<CarDescription>(&message)) {
        if (plan_) return;
        p->car = *car;
        p->described = true;
        send_entrants();
        if (room_) send(RoomPlan{*room_});
    } else if (std::holds_alternative<Loaded>(message)) {
        p->loaded = true;
    } else if (std::holds_alternative<TableSeen>(message)) {
        knows_result_.at(player) = true;
    } else if (const auto* lap = std::get_if<LapReport>(&message)) {
        events_.push_back({player, *lap});
    } else if (const auto* finish = std::get_if<FinishReport>(&message)) {
        events_.push_back({player, *finish});
    }
}

void NetGame::from_host(const Message& message) {
    if (const auto* entrant = std::get_if<Entrant>(&message)) {
        joined(entrant->player, entrant->name, &entrant->car);
    } else if (const auto* room = std::get_if<RoomPlan>(&message)) {
        room_ = room->plan;
    } else if (const auto* plan = std::get_if<RacePlan>(&message)) {
        if (plan_ || !self_ || !players_.at(*self_)) return;
        for (std::optional<NetPlayer>& p : players_)
            if (p && !p->described) p.reset();
        plan_ = *plan;
    } else if (const auto* start = std::get_if<StartSignal>(&message)) {
        if (!start_) start_ = start->at;
        clock_.freeze();
    } else if (const auto* table = std::get_if<RaceTable>(&message)) {
        events_.push_back({net::kHostPlayer, *table});
        if (table->complete) send(TableSeen{});
    }
}

void NetGame::handle_state(uint8_t player, const StatePacket& state) {
    std::optional<NetPlayer>& p = players_.at(player);
    if (!p) return;
    p->latency = state.latency;
    last_sent_.at(player) = state.sent;
    last_received_.at(player) = ticks();
    if (client_ && self_ && player == net::kHostPlayer) clock_.answer(state, state.echo.at(*self_), ticks());
    if (state.car && plan_) events_.push_back({player, *state.car});
}

void NetGame::send_state() {
    last_state_ = now_;
    StatePacket packet;
    packet.sent = ticks();
    if (host_) {
        for (size_t i = 0; i < packet.echo.size(); ++i)
            if (last_sent_[i] != 0) packet.echo[i] = {last_sent_[i], ticks() - last_received_[i]};
    } else {
        // Until the start the best one (it decides how long the start waits), then the newest, for the display.
        packet.latency = start_ ? clock_.newest_latency() : clock_.latency();
    }
    packet.car = car_;
    const std::vector<uint8_t> data = encode_state(packet);
    if (host_) {
        host_->send_state(data);
    } else if (client_) {
        client_->send_state(data);
    }
}

uint8_t NetGame::number() const {
    if (!plan_ || !self_) throw std::logic_error("Net race: nobody has announced one yet");
    return *self_;
}

bool NetGame::ready() const {
    return std::all_of(players_.begin(), players_.end(),
                       [](const std::optional<NetPlayer>& p) { return !p || p->described; });
}

void NetGame::announce(const RacePlan& plan) {
    if (!host_ || plan_ || !ready()) return;
    host_->set_open(false);
    send_entrants();
    send(plan);
    plan_ = plan;
}

void NetGame::send_entrants() {
    for (size_t i = 0; i < players_.size(); ++i)
        if (const std::optional<NetPlayer>& p = players_[i]; p && p->described)
            send(Entrant{static_cast<uint8_t>(i), p->name, p->car});
}

void NetGame::set_room(const RacePlan& plan) {
    if (!host_ || plan_) return;
    room_ = plan;
    send(RoomPlan{plan});
}

void NetGame::send_loaded_when_ready() {
    if (!loaded_ || told_loaded_ || !clock_.good()) return;
    told_loaded_ = true;
    send(Loaded{});
}

void NetGame::start_when_loaded() {
    if (start_ || !loaded_) return;
    uint32_t latency = 0;
    for (size_t i = 0; i < players_.size(); ++i) {
        const std::optional<NetPlayer>& p = players_[i];
        if (!p || p->gone || i == net::kHostPlayer) continue;
        if (!p->loaded) return;
        latency = (std::max)(latency, p->latency);
    }
    latency = (std::min)(latency, to_ticks(1));  // it is only what a player says
    start_ = ticks() + to_ticks(kStartPause) + latency * kStartPerLatency;
    send(StartSignal{*start_});
}

std::optional<double> NetGame::race_clock() const {
    if (!start_) return std::nullopt;
    const int64_t common = int64_t{ticks()} + (host_ ? 0 : clock_.offset());
    return static_cast<double>(common - int64_t{*start_}) / kTicksPerSecond;
}

std::vector<NetGameEvent> NetGame::take_events() {
    return std::exchange(events_, {});
}

void NetGame::send(const Message& message) {
    if (host_) {
        host_->send_message(encode(message));
    } else if (client_ && !ended_) {
        client_->send_message(encode(message));
    }
}

void NetGame::close() {
    if (host_) host_->close();
    if (client_) client_->close();
}

bool NetGame::everyone_knows_result() const {
    for (size_t i = 0; i < players_.size(); ++i) {
        const std::optional<NetPlayer>& p = players_[i];
        if (p && !p->gone && i != net::kHostPlayer && !knows_result_[i]) return false;
    }
    return true;
}

}  // namespace nfsu::netrace
