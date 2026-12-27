#pragma once
// Drives a RaceSimulation by the common clock of a NetGame: tells the others about the own car, puts their cars where
// they are, and brings the result of the host into the race (docs/module-net.md "The race").
#include <array>
#include <optional>
#include <vector>

#include "game/race_simulation.h"
#include "netrace/net_game.h"
#include "netrace/race_referee.h"

namespace nfsu::netrace {

// The race of the plan for this game: own car as racer 0, then the others by their numbers. NetGame::plan must be set.
// Computer opponents and traffic are left out, every game would compute them differently.
[[nodiscard]] RaceSetup make_race_setup(const NetGame& game);

class NetRace {
public:
    // simulation: made from make_race_setup, both live longer than this. Tells the host that the race is loaded.
    NetRace(NetGame& game, RaceSimulation& simulation);

    // Once per frame after NetGame::update: brings the race up to the common clock.
    void update();

    // What the host says about the race so far. Empty before the first message.
    const RaceTable& table() const { return table_; }
    // Racer in the simulation of a player.
    std::optional<size_t> racer_of(uint8_t player) const { return racers_.at(player); }

private:
    void handle(const NetGameEvent& event);
    void place_car(uint8_t player, const StatePacket::Car& car);
    void advance();
    void report_own_race();
    void send_own_car();
    void judge();
    void go_on_alone();
    void apply(const RaceTable& table);
    std::vector<uint8_t> player_numbers() const;
    [[nodiscard]] PlayerResult own_result() const;

    NetGame& game_;
    RaceSimulation& simulation_;
    uint8_t self_ = 0;
    std::array<std::optional<size_t>, net::kMaxPlayers> racers_;
    std::array<uint32_t, net::kMaxPlayers> newest_car_{};
    std::optional<RaceReferee> referee_;  // host, or a player whose host is gone
    RaceTable table_;
    std::vector<LapReport> laps_;  // own
    std::optional<FinishReport> finish_;
    double simulated_ = 0;  // s since the start signal
};

}  // namespace nfsu::netrace
