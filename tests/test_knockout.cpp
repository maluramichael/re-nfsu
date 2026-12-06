// Lap Knock Out (Race::knock_out nach Speed.exe 0x4356dc..0x435756): je Runde scheidet der Letzte aus, wer
// ausscheidet, hat verloren, der letzte Übrige gewinnt. Dazu Ergebniszeilen und Wertung der Karriere.
#include <array>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "game/career_race.h"
#include "game/race.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

// Vier Autos fahren mit festem Tempo auf der Route von Strecke 1003 rückwärts (Event 5), ohne Fahrphysik.
struct Field {
    TrackData track;
    std::unique_ptr<Race> race;
    std::vector<float> distance;
    std::vector<float> speed;
    std::vector<RaceEvent> log;

    Field(const std::string& game, std::vector<float> speeds, bool knockout) : speed(std::move(speeds)) {
        track = load_track_data(ChunkFile::load(path_join(game, "Tracks/TRACKB1003.lzc")));
        RaceConfig config{3, true, false};
        config.zone_resets = false;
        config.knockout = knockout;
        race = std::make_unique<Race>(track, config);
        for (size_t k = 0; k < speed.size(); ++k) race->add_racer("Auto " + std::to_string(k), k == 0);
        const std::vector<StartPose> grid = race->grid(int(speed.size()));
        for (const StartPose& p : grid) distance.push_back(race->route().project(p.position).distance);
        race->start();
    }

    std::vector<VehicleState> states(float dt) {
        std::vector<VehicleState> out;
        for (size_t k = 0; k < speed.size(); ++k) {
            const bool drive = race->state() == RaceState::Running;
            if (drive) distance[k] += speed[k] * dt;
            const RouteSample s = race->route().smooth_at(distance[k]);
            VehicleState v;
            v.position = {s.point.x, s.point.y, 100.0f};
            v.forward = s.tangent;
            v.velocity = s.tangent * (drive ? speed[k] : 0.0f);
            out.push_back(v);
        }
        return out;
    }

    void run() {
        const float dt = 1.0f / 30.0f;
        for (int i = 0; i < 30 * 600 && race->state() != RaceState::Finished; ++i) {
            race->update(dt, states(dt));
            for (const RaceEvent& e : race->take_events()) log.push_back(e);
        }
    }

    std::vector<int> knocked() const {  // Teilnehmer in der Reihenfolge des Ausscheidens
        std::vector<int> out;
        for (const RaceEvent& e : log)
            if (e.type == RaceEventType::KnockedOut) out.push_back(e.racer);
        return out;
    }
};

bool places(const Race& race, std::array<int, 4> expected) {
    for (size_t k = 0; k < 4; ++k)
        if (!race.racer(k).finished || race.racer(k).finish_place != expected[k] || race.racer(k).position != expected[k])
            return false;
    return true;
}

}  // namespace

NFSU_TEST_DATA(race_lap_knockout) {
    Field f(game_dir, {40.0f, 50.0f, 45.0f, 35.0f}, true);
    f.run();
    check(f.race->state() == RaceState::Finished, "Knock Out: alle fertig");
    check(f.knocked() == std::vector<int>({3, 0, 2}), "Ausscheiden: Runde 1 der Langsamste, dann der Dritte, dann der Zweite");
    check(places(*f.race, {3, 1, 2, 4}), "Plätze: letzter Übriger gewinnt");
    const Race& r = *f.race;
    check(!r.racer(1).knocked_out && r.racer(1).max_lap == 3, "Sieger fährt alle 3 Runden");
    check(r.racer(3).knocked_out && r.racer(3).max_lap == 0 && r.racer(0).max_lap == 1 && r.racer(2).max_lap == 2,
          "Ausgeschiedene zählen keine Runden mehr");
    check(r.racer(3).finish_time < r.racer(0).finish_time && r.racer(0).finish_time < r.racer(2).finish_time &&
              r.racer(2).finish_time <= r.racer(1).finish_time,
          "Zeiten des Ausscheidens steigen");
    // Der Letzte fliegt erst, wenn der Vorletzte über die Linie ist, nicht schon beim Führenden.
    const double lap_of_third = r.racer(0).lap_times.empty() ? 0 : r.racer(0).lap_times[0];
    check(std::fabs(r.racer(3).finish_time - lap_of_third) < 0.1, "Ausscheiden mit der Runde des Vorletzten");

    Field normal(game_dir, {40.0f, 50.0f, 45.0f, 35.0f}, false);
    normal.run();
    check(normal.knocked().empty() && places(*normal.race, {3, 1, 2, 4}) && normal.race->racer(3).max_lap == 3,
          "ohne Knock Out fährt jeder ins Ziel");

    // Karriere: Event 5 ist Lap Knock Out. Wer ausscheidet, hat verloren, auch wenn die anderen noch fahren.
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CareerEvent> events = load_career_events(frontb);
    const CareerEvent* e = find_career_event(events, 5);
    const std::vector<CarPreset> presets = load_car_presets(frontb);
    check(e && e->mode == 5, "Event 5 ist Lap Knock Out");
    CareerRun run(*e, 1, career_entrants(*e, "MIATA", presets));
    check(career_race_setup(run, {}).knockout && career_race_setup(run, {}).laps == 3 &&
              career_race_setup(run, {}).opponent_cars.size() == 3,
          "Renneinstellung: Knock Out, 3 Runden, 3 Gegner");

    Field slow(game_dir, {30.0f, 50.0f, 45.0f, 40.0f}, true);
    const float dt = 1.0f / 30.0f;
    while (!slow.race->racer(0).finished && slow.race->race_time() < 600) {
        slow.race->update(dt, slow.states(dt));
        for (const RaceEvent& ev : slow.race->take_events()) slow.log.push_back(ev);
    }
    const std::vector<StageRow> rows = career_stage_rows(*slow.race, run.entrants());
    check(slow.race->racer(0).knocked_out && slow.race->state() == RaceState::Running, "Spieler raus, Rennen läuft noch");
    check(rows.size() == 4 && rows.back().id == 0 && rows.back().place == 4 && !career_stage_won(run, rows),
          "ausgeschiedener Spieler ist Vierter und hat verloren");
    run.record_stage(rows);
    check(!run.player_won(), "Karriere: Event verloren");

    Field fast(game_dir, {50.0f, 45.0f, 40.0f, 35.0f}, true);
    fast.run();
    const std::vector<StageRow> won = career_stage_rows(*fast.race, run.entrants());
    check(!won.empty() && won.front().id == 0 && career_stage_won(run, won), "letzter Übriger: Event gewonnen");
}

// Ganzes Rennen mit Fahrphysik und vier KI-Autos wie in der Karriere (Event 103, Strecke 1001): genau einer bleibt übrig.
NFSU_TEST_DATA(race_lap_knockout_sim) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CareerEvent> events = load_career_events(frontb);
    const CareerRun run(*find_career_event(events, 103), 1,
                        career_entrants(*find_career_event(events, 103), "MIATA", load_car_presets(frontb)));
    RaceSetup setup = career_race_setup(run, {});
    setup.autodrive = true;
    RaceSimulation sim(game_dir, setup);
    int knocked = 0;
    for (int i = 0; i < 60 * 600 && sim.race().state() != RaceState::Finished; ++i) {
        sim.update(RaceSimulation::kStep);
        for (const RaceEvent& e : sim.take_events()) knocked += e.type == RaceEventType::KnockedOut;
    }
    for (int i = 0; i < 180; ++i) sim.update(RaceSimulation::kStep);  // Blinken zu Ende
    check(sim.race().state() == RaceState::Finished && knocked == 3, "3 Autos ausgeschieden, Rennen beendet (" +
                                                                       std::to_string(knocked) + ")");
    int winners = 0, hidden = 0;
    for (size_t k = 0; k < sim.racer_count(); ++k) {
        winners += !sim.race().racer(k).knocked_out && sim.race().racer(k).finish_place == 1;
        hidden += !sim.car_visible(k);
    }
    check(winners == 1, "genau ein Sieger");
    // Ausgeschiedene Gegner sind weg; der Spieler bleibt sichtbar, auch wenn er ausgeschieden ist.
    check(hidden == (sim.race().racer(0).knocked_out ? 2 : 3) && sim.car_visible(0), "ausgeschiedene Gegner unsichtbar");
}
