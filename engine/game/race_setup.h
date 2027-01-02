#pragma once
// What a race is set up with: track, cars, rules and options of the players (RaceSimulation).
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "config/street_props_mode.h"
#include "game/over_car.h"
#include "game/quick_race.h"
#include "game/remote_car.h"
#include "physics/car_info.h"
#include "physics/vehicle.h"

namespace nfsu {

constexpr int kDragPlaces = 4;

struct RaceSetup {
    int track_id = 1001;
    int laps = 2;
    bool reverse = false;
    std::string player_car = "RX7";
    std::vector<std::string> opponent_cars;  // je Eintrag ein KI-Gegner
    // Split screen (game type 4 in [0x777b3c]): the car of the second human, empty = one player. Two players race
    // alone, without AI opponents (0x4b4c6b sets [0x78a314] = 0); no knockout and no free run (the mode screen leaves
    // them out, 0x4b783f and 0x4b793f).
    std::string second_car{};                      // NOLINT(readability-redundant-member-init)
    std::optional<UpgradeSpec> second_upgrades{};  // unset: as player 1. NOLINT(readability-redundant-member-init)
    bool autodrive = false;                        // Spielerauto fährt die KI
    // Entwicklerschalter Über-Auto (-overcar) nur für das Spielerauto (Vehicle::set_boost).
    OverCar over_car;
    // Können der KI 0..9 (Schnellrennen mittel: 3..5 nach 0x77a428, vermutet die Mitte) und Gummiband an
    // ([0x78a400], Optionsbyte des Schnellrennens +0x1f).
    int ai_skill = 4;
    // Karriere: Können je Gegner (EventDesc Gegnerzeile +0x10 je Schwierigkeit), sonst ai_skill.
    std::vector<int> opponent_skills;
    // Career: fixed car rating per opponent (EventDesc opponent row +0x16), -1 tunes to the player's rating
    // (physics/ride_rating.h). Without an entry -1, as in every race outside the career (0x4b4380).
    std::vector<int> opponent_ratings;
    std::vector<int> opponent_aggression;  // career: class 0..2 per opponent (+0x18), without an entry 1 (0x4b42b6)
    // Quick race from the menu: opponents without a skill of their own roll one by the difficulty (0x4b42a1).
    bool roll_skills = false;
    float rubber_strength = 1.0f;  // S des Gummibands ([0x78a404] = EventDesc +0x12c, Schnellrennen 1.0)
    // Drag in the career: row 0..2 of the opponents' pedal limits (EventDesc +0x148), a quick race takes its
    // difficulty.
    int career_pedal_limit_row = 2;
    float drift_factor = 1.0f;  // Punktefaktor der Drift-Gegner ([0x78a380] = EventDesc +0x13c[Schwierigkeit])
    // Level 0..3 of all paths of the player's car (BuildCarPhysicsInfo 0x575960).
    int tune = 0;
    // Levels per path from the garage, replace tune when set.
    std::optional<UpgradeSpec> upgrades;
    bool catch_up = true;
    bool knockout = false;  // Lap Knock Out (RaceConfig::knockout)
    // Free run of the quick race (0x4b5090): alone on the track without an end (RaceConfig::free_run), opponent_cars is
    // ignored.
    bool free_run = false;
    // Zeitfahrt: Mit autodrive fährt der Prüffahrer (game/racing_line.h) statt der Routen-KI.
    bool time_trial = false;
    DriveMode mode = DriveMode::Street;  // Fahrphysik der Rennart (Drag, Drift)
    bool drift_physics = false;          // cheat code: all cars drive as in a drift race, without effect in drag
    bool stability_control = true;       // option of the player, only for the player's car
    int difficulty = 1;                  // [0x78a3fc] 0..2, Schnellrennen Optionen +0x14
    bool career = false;                 // Karriere-Event (Drag: Faktoren und Startplatz, game/drag_race)
    uint32_t seed = 1;                   // Drag: Tausch der Startplätze; Zufall des Verkehrs
    // Verkehrsstufe 0..3 des Rennens ([0x78a2f0], game/traffic.h race_traffic_level). Das Gummiband wählt seine Kurve
    // danach (0x44c0e0). traffic_cars = false (nfsu.ini traffic = off) lässt nur die Autos weg.
    int traffic_level = 0;
    bool traffic_cars = true;
    StreetPropsMode street_props = StreetPropsMode::Original;  // nfsu.ini street_props
    // Race between games (engine/netrace): the other players take the place of opponent_cars and nobody else drives.
    std::vector<RemoteEntry> remotes;
    int start = 0;                        // as RemoteEntry::start, for the player of this game
    std::optional<float> countdown_step;  // s per digit, from the start scene; unset: as in RaceConfig
    double time_limit = 0;                // Zeitfahrt: Limit in s (EventDesc +0x1c), für den Zeitbonus der Style-Punkte
};

// Physics of all cars of the race. The rules go by RaceSetup::mode ([0x735fa0] beside [0x78a345], 0x4607a0).
DriveMode drive_physics(const RaceSetup& setup);

// The cars on the track by racer, those of the players at this screen first.
std::vector<std::string> race_cars(const RaceSetup& setup);

// By racer the place on the grid, 0 = first. Drag races always have four places, whatever the number of cars.
std::vector<int> grid_slots(const RaceSetup& setup, int racers);

// What the options screen says (0x4b49e0 to 0x4b59b0). Laps count in circuit and drift, the other modes and the stages
// of a series have their own.
void apply_quick_race_options(const QuickRaceOptions& options, bool own_laps, RaceSetup& setup);

}  // namespace nfsu
