#include "game/race_setup.h"

#include <algorithm>
#include <numeric>

#include "game/drag_race.h"
#include "game/traffic.h"

namespace nfsu {
namespace {

// Every game has its own player as racer 0, so the grid goes by the number of the player.
std::vector<int> places_between_games(const RaceSetup& setup) {
    std::vector<int> starts = {setup.start};
    for (const RemoteEntry& e : setup.remotes) starts.push_back(e.start);
    std::vector<int> places(starts.size());
    for (size_t i = 0; i < places.size(); ++i)  // gaps in the numbers do not count
        places[i] = int(std::count_if(starts.begin(), starts.end(), [&](int other) { return other < starts[i]; }));
    return places;
}

}  // namespace

DriveMode drive_physics(const RaceSetup& setup) {
    return setup.drift_physics && setup.mode != DriveMode::Drag ? DriveMode::Drift : setup.mode;
}

std::vector<std::string> race_cars(const RaceSetup& setup) {
    std::vector<std::string> cars = {setup.player_car};
    // No opponents on the track in drift (EventDesc +0x128 is 0 there, rivals.md), they only score.
    if (!setup.remotes.empty())
        for (const RemoteEntry& e : setup.remotes) cars.push_back(e.car);
    else if (!setup.second_car.empty())
        cars.push_back(setup.second_car);
    else if (setup.mode != DriveMode::Drift && !setup.free_run)
        cars.insert(cars.end(), setup.opponent_cars.begin(), setup.opponent_cars.end());
    if (setup.mode == DriveMode::Drag && cars.size() > size_t(kDragPlaces)) cars.resize(size_t(kDragPlaces));
    return cars;
}

std::vector<int> grid_slots(const RaceSetup& setup, int racers) {
    const bool between_games = !setup.remotes.empty();
    std::vector<int> places(static_cast<size_t>(racers));
    std::iota(places.begin(), places.end(), 0);
    if (between_games) places = places_between_games(setup);
    if (setup.mode != DriveMode::Drag) return places;
    // The four places are dealt to the numbers (0x4b4610), between games with the seed of the host.
    const std::vector<int> dealt = DragRace::grid_slots(racers, setup.career && !between_games, setup.seed);
    for (int& place : places) place = dealt.at(size_t(place));
    return places;
}

void apply_quick_race_options(const QuickRaceOptions& options, bool own_laps, RaceSetup& setup) {
    if (own_laps) setup.laps = options.laps;
    setup.difficulty = options.skill;
    setup.catch_up = options.catch_up;
    setup.traffic_level = race_traffic_level(options.traffic, setup.mode == DriveMode::Drift, -1);
    setup.opponent_skills.clear();
    setup.opponent_ratings.clear();
    setup.opponent_aggression.clear();
    setup.roll_skills = true;
}

}  // namespace nfsu
