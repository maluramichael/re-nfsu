#pragma once
// What games tell each other in a race (docs/module-net.md "The race"): messages that arrive exactly once and in
// order, and the state of a car, of which only the newest counts. Everything read here comes from strangers: a reader
// gives nothing back unless length, range and every single number are right.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "assets/car_livery.h"
#include "game/online_reputation.h"
#include "game/remote_car.h"
#include "net/game_protocol.h"
#include "physics/car_info.h"

namespace nfsu::netrace {

// Times go over the line in ticks of the original's clock (0x73ad34, 0.00025 s), so that every game shows the same.
constexpr double kTicksPerSecond = 4000;
[[nodiscard]] uint32_t to_ticks(double seconds);
[[nodiscard]] double to_seconds(uint32_t ticks);

// Counts up when a message changes. Part of the version two games compare before they play together.
constexpr int kRaceProtocolVersion = 2;

// Player to host: the car somebody wants to drive (MSG_R_BI_CARDESCRIPTION), and how good he is.
struct CarDescription {
    std::string car;
    std::string paint, rim;  // as the switches -paint and -rim, empty = stock
    UpgradeSpec upgrades;
    CarPartChoices parts;
    uint32_t reputation = kLowestReputation;  // game/online_reputation.h
};

// Host to all, for every player: when somebody has joined or changed, and before the plan.
struct Entrant {
    uint8_t player = 0;
    std::string name;
    CarDescription car;
};

// Host to all: this is the race, load it.
struct RacePlan {
    uint16_t track = 0;
    uint8_t laps = 1;
    DriveMode mode = DriveMode::Street;
    bool reverse = false, knockout = false;
    bool sprint = false;  // one way, only for what the menu shows
    uint8_t difficulty = 1;
    uint32_t seed = 1;
};

// Host to all while the players wait: the race the host has chosen so far. Nothing starts with it.
struct RoomPlan {
    RacePlan plan;
};

// Player to host: the race is loaded.
struct Loaded {};

// Host to all: GO minus the countdown, on the clock of the host.
struct StartSignal {
    uint32_t at = 0;  // ticks
};

struct LapReport {
    uint8_t lap = 0;    // 1 = the first one that is complete
    uint32_t time = 0;  // ticks since GO
};

enum class Ending : uint8_t { Running, Finished, KnockedOut, BlownEngine, Totaled, Disconnected };

// How the race went for one player. place is only valid from the host.
struct PlayerResult {
    Ending ending = Ending::Running;
    uint8_t place = 0;
    uint32_t time = 0, best_lap = 0;  // ticks, best_lap 0 = none
    float points = 0;                 // drift
    float top_speed = 0;              // m/s, drag
    uint8_t shifts = 0, perfect_shifts = 0;
};

// Player to all when their own race is over (MSG_R_BI_DRIVERFINISH).
struct FinishReport {
    PlayerResult result;
};

// Host to all after every change. The one with complete = true is the result of the race.
struct RaceTable {
    std::array<std::optional<PlayerResult>, net::kMaxPlayers> players;
    bool complete = false;
};

// Player to host: the complete table has arrived, the host may go.
struct TableSeen {};

using Message = std::variant<CarDescription, Entrant, RacePlan, Loaded, StartSignal, LapReport, FinishReport, RaceTable,
                             TableSeen, RoomPlan>;
[[nodiscard]] std::vector<uint8_t> encode(const Message& message);
[[nodiscard]] std::optional<Message> decode(const std::vector<uint8_t>& data);

// The clocks of host and player: the host sends back when he got the last state of each player, as in NTP.
struct ClockEcho {
    uint32_t sent = 0;  // time of the player's state on the clock of the player, ticks
    uint32_t held = 0;  // how long the host had it, ticks
};

// A car on the road. Not inside StatePacket: libstdc++ refuses std::optional::emplace there.
struct CarReport {
    uint32_t race_time = 0;  // ticks since the start signal
    uint32_t go_time = 0;    // ticks since GO, as in the reports
    RemoteState state;
};

// State packet of a player, ten times a second from joining to the end.
struct StatePacket {
    uint32_t sent = 0;                             // ticks on the clock of the sender
    uint32_t latency = 0;                          // ticks for one way, measured by a player
    std::array<ClockEcho, net::kMaxPlayers> echo;  // only from the host
    std::optional<CarReport> car;                  // once the race runs
};
[[nodiscard]] std::vector<uint8_t> encode_state(const StatePacket& packet);
[[nodiscard]] std::optional<StatePacket> decode_state(const std::vector<uint8_t>& data);

}  // namespace nfsu::netrace
