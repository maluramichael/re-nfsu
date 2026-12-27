#include "quick_race_setup.h"

#include <cstdlib>

#include "scene_util.h"

namespace nfsu::app {

RaceSetup quick_race_setup(const Options& opt, const ModeRequest& request, const CarCatalog& catalog) {
    RaceSetup setup;
    setup.track_id = std::atoi(request.track.c_str());
    setup.laps = opt.laps;
    setup.reverse = request.reverse;
    setup.player_car = request.car;
    setup.opponent_cars = pick_opponents(catalog, request.car, opt.opponents);
    if (request.has_levels) {
        UpgradeSpec spec;
        spec.level = request.levels;
        spec.junkman = request.junkman;
        setup.upgrades = spec;
    }
    setup.difficulty = opt.difficulty;
    // Rennart: Drag fährt eine Runde (0x434270), Drift und Drag schalten die Fahrphysik um.
    if (request.event == "drag") setup.mode = DriveMode::Drag, setup.laps = 1;
    if (request.event == "drift") setup.mode = DriveMode::Drift;
    // Lap Knock Out fährt auch im Schnellrennen immer 3 Runden (0x4b4e60).
    if (request.event == "knockout") setup.knockout = true, setup.laps = 3;
    if (request.event == "freerun") setup.free_run = true, setup.opponent_cars.clear();
    // Verkehr wie die Rennoption des Schnellrennens (Optionsblock +0x18), Drift ohne (0x4b59b0).
    setup.traffic_level = race_traffic_level(kQuickRaceTraffic, setup.mode == DriveMode::Drift, -1);
    if (request.second) {  // split screen
        setup.second_car = request.second->car;
        if (request.second->has_levels) {
            UpgradeSpec spec;
            spec.level = request.second->levels;
            setup.second_upgrades = spec;
        }
    }
    return setup;
}

}  // namespace nfsu::app
