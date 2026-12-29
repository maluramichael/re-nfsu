#pragma once
// One game of a race between games, from joining to the start signal and until everybody knows the result: who takes
// part with which car, the common clock, the start, and the packets during the race (docs/module-net.md "The race").
// Without sockets and without a clock of its own, like net/session.h.
#include <array>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "net/session.h"
#include "netrace/race_messages.h"
#include "netrace/shared_clock.h"

namespace nfsu::netrace {

struct NetPlayer {
    std::string name;
    CarDescription car;
    bool described = false;  // car is set
    bool loaded = false;
    bool gone = false;
    uint32_t latency = 0;  // ticks for one way
};

// What the race has to know. Everything else stays in NetGame.
struct NetGameEvent {
    uint8_t player = 0;
    std::variant<LapReport, FinishReport, RaceTable, CarReport> what;
};

struct HostSettings {
    net::HostInfo info;
    std::string player_name;
};

class NetGame {
public:
    static constexpr double kStateInterval = 0.1;  // s, 10 per second, Speed.exe 1.4, 0x6f3d8c

    // The transport must live longer than the game.
    NetGame(net::DatagramTransport& transport, const HostSettings& settings, CarDescription car);
    NetGame(net::DatagramTransport& transport, const net::NetAddress& host, const net::JoinRequest& request,
            CarDescription car);

    // Once per frame. now in seconds, never goes back.
    void update(double now);

    bool is_host() const { return host_.has_value(); }
    // Our number, as soon as the host has taken us.
    std::optional<uint8_t> self() const { return self_; }
    const std::array<std::optional<NetPlayer>, net::kMaxPlayers>& players() const { return players_; }
    size_t player_count() const;
    // There and back to player i, empty: not measured, silent for 3 s, or no connection of ours (a player only has
    // the one to the host, the host one to each player).
    std::optional<double> round_trip_ms(size_t i) const;
    // State and other packets of our connections since the start.
    net::Traffic traffic() const;
    // What keeps our connections alive while nobody calls update(), for net::LoadKeepAlive.
    std::vector<net::Datagram> signs_of_life() const;
    // Player: why the connection is over. Never set for the host.
    std::optional<net::EndReason> ended() const { return ended_; }
    // Host: the connection to a player of the announced race was lost, he did not leave.
    bool lost_a_player() const { return lost_a_player_; }

    // Host: everybody has said which car, the race can be announced.
    bool ready() const;
    void announce(const RacePlan& plan);
    // Host: what is planned so far, for everybody who waits. Player: what the host has told.
    void set_room(const RacePlan& plan);
    const std::optional<RacePlan>& room() const { return room_; }
    // Set once the host has announced the race and all cars are known.
    const std::optional<RacePlan>& plan() const { return plan_; }
    // Our number for the time after the announcement. Throws std::logic_error before it.
    uint8_t number() const;
    void report_loaded() { loaded_ = true; }
    // Seconds since the start signal, the same in every game. Negative before it.
    std::optional<double> race_clock() const;

    // During the race.
    std::vector<NetGameEvent> take_events();
    void send(const Message& message);
    void set_car(const CarReport& car) { car_ = car; }
    // Leaves the game, the others see it at once.
    void close();
    // Host: every player has seen the complete table or is gone, so nobody misses him.
    bool everyone_knows_result() const;

private:
    void handle(const net::SessionEvent& event);
    void joined(uint8_t player, const std::string& name, const CarDescription* car = nullptr);
    void left(uint8_t player);
    void handle_message(uint8_t player, const Message& message);
    void from_player(uint8_t player, const Message& message);
    void from_host(const Message& message);
    void handle_state(uint8_t player, const StatePacket& state);
    void send_state();
    void send_entrants();
    void send_loaded_when_ready();
    void start_when_loaded();
    uint32_t ticks() const { return to_ticks(now_ - epoch_) + 1; }  // 0 means "none"

    std::optional<net::GameHost> host_;
    std::optional<net::GameClient> client_;
    std::optional<uint8_t> self_;
    CarDescription own_car_;
    std::array<std::optional<NetPlayer>, net::kMaxPlayers> players_;
    std::array<bool, net::kMaxPlayers> knows_result_{};
    std::array<uint32_t, net::kMaxPlayers> last_sent_{};      // clock of the player in his last state
    std::array<uint32_t, net::kMaxPlayers> last_received_{};  // when it came, our clock
    std::optional<net::EndReason> ended_;
    std::optional<RacePlan> plan_, room_;
    std::optional<uint32_t> start_;  // ticks on the clock of the host
    SharedClock clock_;
    bool loaded_ = false, told_loaded_ = false, lost_a_player_ = false;
    std::optional<CarReport> car_;
    std::vector<NetGameEvent> events_;
    std::optional<double> last_state_;
    bool started_ = false;
    double epoch_ = 0, now_ = 0;
};

}  // namespace nfsu::netrace
