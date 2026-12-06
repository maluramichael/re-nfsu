#include "game/career_race.h"

#include <algorithm>
#include <numeric>

namespace nfsu {

int career_opponent_count(const CareerEvent& event) {
    if (event.mode == 4) return 0;
    if (event.mode == 3) return 3;
    return int(event.opponents.size());
}

std::vector<CareerEntrant> career_entrants(const CareerEvent& event, const std::string& player_car,
                                           const std::vector<std::string>& opponent_cars) {
    std::vector<CareerEntrant> out = {{0, "Player", player_car}};
    const int n = career_opponent_count(event);
    for (int k = 0; k < n; ++k) {
        const std::string car = size_t(k) < opponent_cars.size() ? opponent_cars[size_t(k)] : player_car;
        const std::string name = size_t(k) < event.opponents.size() && !event.opponents[size_t(k)].name.empty()
                                     ? event.opponents[size_t(k)].name
                                     : car;
        out.push_back({100 + k, name, car});
    }
    return out;
}

RaceSetup career_race_setup(const CareerRun& run, const std::array<int, 11>& levels) {
    const CareerEvent& e = run.event();
    const CareerStage& stage = run.stage();
    RaceSetup setup;
    setup.track_id = stage.track;
    setup.reverse = stage.reverse != 0;
    setup.laps = stage.laps > 0 ? stage.laps : 1;
    setup.difficulty = run.difficulty();
    if (e.mode == 1) setup.mode = DriveMode::Drag, setup.laps = 1;  // Drag fährt eine Runde (0x434270)
    if (e.mode == 3) setup.mode = DriveMode::Drift;
    setup.player_car = run.entrants().front().car;
    for (size_t k = 1; k < run.entrants().size(); ++k) setup.opponent_cars.push_back(run.entrants()[k].car);
    UpgradeSpec spec;
    spec.level = levels;
    setup.upgrades = spec;
    return setup;
}

std::vector<StageRow> career_stage_rows(const Race& race, const std::vector<CareerEntrant>& entrants) {
    const size_t n = (std::min)(race.racer_count(), entrants.size());
    std::vector<size_t> order(n);
    std::iota(order.begin(), order.end(), size_t(0));
    auto key = [&](size_t k) {
        const RacerStatus& r = race.racer(k);
        return r.finished ? r.finish_place : 100 + r.position;
    };
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return key(a) < key(b); });
    std::vector<StageRow> rows;
    for (size_t place = 0; place < order.size(); ++place) {
        const RacerStatus& r = race.racer(order[place]);
        rows.push_back({entrants[order[place]].id, int(place) + 1, r.finished, r.finished ? r.finish_time : 0});
    }
    return rows;
}

std::vector<StageRow> career_drift_rows(const std::vector<DriftScore>& board, const RacerStatus& player) {
    std::vector<StageRow> rows;
    for (size_t place = 0; place < board.size(); ++place) {
        const bool human = board[place].human;
        // Die Wertungsgegner fahren nicht auf der Strecke; ihre Zeile zählt als beendet.
        rows.push_back({board[place].id, int(place) + 1, human ? player.finished : true,
                        human && player.finished ? player.finish_time : 0});
    }
    return rows;
}

std::vector<StageRow> career_stage_rows(const RaceSimulation& sim, const CareerRun& run) {
    if (sim.drift()) return career_drift_rows(sim.drift()->leaderboard(), sim.race().racer(0));
    return career_stage_rows(sim.race(), run.entrants());
}

}  // namespace nfsu
