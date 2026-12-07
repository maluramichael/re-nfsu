#include "game/career_race.h"

#include <algorithm>
#include <numeric>

namespace nfsu {

int career_opponent_count(const CareerEvent& event) {
    return event.mode == 4 ? 0 : int(event.opponents.size());
}

std::vector<CareerEntrant> career_entrants(const CareerEvent& event, const std::string& player_car,
                                           const std::vector<CarPreset>& presets, const std::string& player_name) {
    std::vector<CareerEntrant> out = {{0, player_name, player_car}};
    const int n = career_opponent_count(event);
    for (int k = 0; k < n; ++k) {
        const CareerOpponent& op = event.opponents[size_t(k)];
        const CarPreset* preset = find_car_preset(presets, op.preset_hash);
        const std::string car = preset ? preset->car : player_car;
        out.push_back({100 + k, op.name.empty() ? car : op.name, car, op.preset_hash});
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
    // Drag fährt eine Runde (0x434270); in der Karriere ohne Schwierigkeitsfaktoren und vom ersten Startplatz.
    if (e.mode == 1) setup.mode = DriveMode::Drag, setup.laps = 1, setup.career = true;
    if (e.mode == 3) setup.mode = DriveMode::Drift;
    setup.knockout = e.mode == 5;    // 0x4b5df0: [0x78a30c] = 3
    setup.time_trial = e.mode == 4;  // [0x78a30c] = 2
    if (setup.time_trial) setup.time_limit = e.time_limit[run.difficulty()];
    setup.player_car = run.entrants().front().car;
    for (size_t k = 1; k < run.entrants().size(); ++k) {
        setup.opponent_cars.push_back(run.entrants()[k].car);
        // 0x4b4040: Werte außerhalb 0..9 werden -1, die KI nimmt dann max(0, Können).
        const int skill = e.opponents.at(k - 1).skill[run.difficulty()];
        setup.opponent_skills.push_back(skill >= 0 && skill <= 9 ? skill : 0);
    }
    // 0x4b5df0: EventDesc +0x134 nach [0x78a2f0]; Verkehr und Kurve des Gummibands.
    setup.traffic_level = race_traffic_level(int(e.traffic_level), setup.mode == DriveMode::Drift, -1);
    setup.rubber_strength = e.rubber_band;
    setup.drift_factor = e.ai_factor[run.difficulty()];
    UpgradeSpec spec;
    spec.level = levels;
    setup.upgrades = spec;
    return setup;
}

std::vector<StageRow> career_stage_rows(const Race& race, const std::vector<CareerEntrant>& entrants) {
    const size_t n = (std::min)(race.racer_count(), entrants.size());
    std::vector<size_t> order(n);
    std::iota(order.begin(), order.end(), size_t(0));
    // Race::rank: im Ziel nach Zielplatz, dann die Fahrenden, Ausgeschiedene zuletzt.
    std::stable_sort(order.begin(), order.end(),
                     [&](size_t a, size_t b) { return race.racer(a).position < race.racer(b).position; });
    std::vector<StageRow> rows;
    for (size_t place = 0; place < order.size(); ++place) {
        const RacerStatus& r = race.racer(order[place]);
        const bool home = r.finished && !r.retired;  // Motor- oder Totalschaden im Drag ist kein Zieleinlauf
        rows.push_back({entrants[order[place]].id, int(place) + 1, home, home ? r.finish_time : 0});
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

bool career_stage_won(const CareerRun& run, const std::vector<StageRow>& rows) {
    for (const StageRow& r : rows) {
        if (r.id != 0) continue;
        if (!r.finished) return false;
        if (run.event().mode == 4) return r.time > 0 && r.time < run.event().time_limit[run.difficulty()];
        return r.place == 1;
    }
    return false;
}

std::vector<StageRow> career_forced_win(const CareerRun& run, std::vector<StageRow> rows) {
    const double limit = run.event().time_limit[run.difficulty()];
    StageRow me{0, 1, true, run.event().mode == 4 ? limit - 0.01 : 0};
    std::vector<StageRow> out;
    for (const StageRow& r : rows)
        if (r.id == 0) {
            if (run.event().mode != 4) me.time = r.time;
        }
    out.push_back(me);
    std::stable_sort(rows.begin(), rows.end(), [](const StageRow& a, const StageRow& b) { return a.place < b.place; });
    for (StageRow r : rows) {
        if (r.id == 0) continue;
        r.place = int(out.size()) + 1;
        out.push_back(r);
    }
    return out;
}

std::vector<StageRow> career_stage_rows(const RaceSimulation& sim, const CareerRun& run) {
    if (sim.drift()) return career_drift_rows(sim.drift()->leaderboard(), sim.race().racer(0));
    return career_stage_rows(sim.race(), run.entrants());
}

}  // namespace nfsu
