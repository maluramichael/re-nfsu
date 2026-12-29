// Durchlauf der Karriere ohne Grafik von Anfang bis Ende (game/career.h, career_run.h, career_race.h): jedes Event
// erreichbar, jede Sperre lösbar, jede Etappe fahrbar.
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/career.h"
#include "game/career_race.h"
#include "game/race_simulation.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

struct CareerData {
    std::vector<CareerEvent> events;
    std::vector<UpgradePrice> prices;
    std::vector<CarPreset> presets;
    int start_price = 0;
    std::string start_car;
};

CareerData load_data(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    CareerData d{load_career_events(frontb), load_upgrade_prices(frontb), load_car_presets(frontb), 0, ""};
    // Startauto des Überspring-Pfads: CarTypeInfo-Index 2.
    const std::vector<CarTypeInfo> cars = load_car_types(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    d.start_car = cars.at(2).name;
    d.start_price = cars.at(2).price;
    return d;
}

// Ergebnis einer Etappe: der Spieler an Platz place, im Ziel.
std::vector<StageRow> rows_with_player_at(const CareerRun& run, int place) {
    std::vector<StageRow> rows;
    int next = 1;
    for (const CareerEntrant& e : run.entrants()) {
        if (e.id == 0) continue;
        if (next == place) ++next;
        rows.push_back({e.id, next++, true, 200});
    }
    const double time = run.event().mode == 4 ? run.event().time_limit[run.difficulty()] - 1.0 : 100.0;
    rows.push_back({0, place, true, time});
    return rows;
}

struct Playthrough {
    int races = 0, stages = 0, safety = 0, lowest_cash = 1 << 30, bad_setups = 0;
    std::string stopped;  // leer = bis zum Finale
};

// Spielt die Karriere in der Reihenfolge von Career::next_event. Reiner Logiktest ohne Rennen: die
// Ergebnisse sind vorgegeben.
Playthrough play(const CareerData& data, Career& c, int difficulty, const std::set<std::string>& cars) {
    Playthrough p;
    while (!c.finished() && p.races < 400) {
        const uint32_t chosen = c.next_event();
        if (!chosen) {
            p.stopped = "kein fahrbares Event, offen " + std::to_string(c.open_events().size()) + ", Bargeld " +
                        std::to_string(int(c.cash()));
            break;
        }
        const CareerEvent& e = *c.event(chosen);
        p.safety += e.kind == 8;
        c.start_event(chosen);
        CareerRun run(e, difficulty, career_entrants(e, c.car(), data.presets));
        for (;;) {
            const RaceSetup s = career_race_setup(run, c.levels());
            p.bad_setups += s.track_id != run.stage().track || !cars.count(s.player_car) ||
                            s.opponent_cars.size() + 1 != run.entrants().size() || s.laps < 1;
            for (const std::string& car : s.opponent_cars) p.bad_setups += !cars.count(car);
            run.record_stage(rows_with_player_at(run, 1));
            ++p.stages;
            if (!run.advance()) break;
        }
        ++p.races;
        if (!finish_career_run(c, run)) {
            p.stopped = "Event " + std::to_string(chosen) + " trotz ersten Plätzen verloren";
            break;
        }
        p.lowest_cash = (std::min)(p.lowest_cash, int(c.cash()));
    }
    return p;
}

std::set<std::string> drivable_cars(const std::string& game_dir) {
    std::set<std::string> out;
    for (const CarTypeInfo& t : load_car_types(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"))))
        if (!t.is_traffic() && file_exists(path_join(path_join(path_join(game_dir, "Cars"), t.name), "GEOMETRY.BIN")))
            out.insert(t.name);
    return out;
}

// One combination of track, direction and race type that the career asks for, and the first stage that has it.
struct StageKind {
    const CareerEvent* event;
    int stage;
    std::string name;
};

// Sorted by race type first: mode 4 takes 10 to 20 times as long as the others, so every n-th kind spreads it evenly.
// The kinds point into data.
std::vector<StageKind> stage_kinds(const CareerData& data) {
    std::map<std::tuple<int, int, int>, StageKind> kinds;
    for (const CareerEvent& e : data.events)
        for (size_t s = 0; s < e.stages.size(); ++s) {
            const int track = int(e.stages[s].track), reverse = int(e.stages[s].reverse), mode = int(e.mode);
            const std::string name = std::to_string(track) + (reverse ? "r" : "") + "/mode " + std::to_string(mode) +
                                     " (event " + std::to_string(e.id) + ")";
            kinds.emplace(std::make_tuple(mode, track, reverse), StageKind{&e, int(s), name});
        }
    std::vector<StageKind> out;
    out.reserve(kinds.size());
    for (const auto& [key, kind] : kinds) out.push_back(kind);
    return out;
}

// Drives the first 15 s of the stage: the race loads, the race AI gets the player's car off the start and there is a
// result row for every entrant.
bool stage_drives_off(const std::string& game_dir, const CareerData& data, const StageKind& kind) {
    CareerRun run(*kind.event, 1, career_entrants(*kind.event, data.start_car, data.presets));
    for (int s = 0; s < kind.stage; ++s) {
        run.record_stage(rows_with_player_at(run, 1));
        run.advance();
    }
    RaceSetup setup = career_race_setup(run, {});
    setup.autodrive = true;
    RaceSimulation sim(game_dir, setup);
    const float start = sim.race().racer(0).progress;
    for (int i = 0; i < 60 * 15; ++i) sim.update(RaceSimulation::kStep);
    return sim.race().racer(0).progress > start && career_stage_rows(sim, run).size() == run.entrants().size();
}

// One case for all kinds would set the length of the whole parallel run (tools/test.py), so
// career_all_stages_drive_1 to _5 take every fifth kind each. Driving to the finish takes too long for the tests, the
// autopilot does that (tools/autopilot.py).
constexpr size_t kStageParts = 5;

void drive_stage_kinds(const std::string& game_dir, size_t part) {
    const Fpu24 fpu;
    const CareerData data = load_data(game_dir);
    const std::vector<StageKind> kinds = stage_kinds(data);
    int driven = 0;
    std::string broken;
    for (size_t i = part - 1; i < kinds.size(); i += kStageParts) {
        try {
            if (!stage_drives_off(game_dir, data, kinds[i])) broken += " " + kinds[i].name;
            ++driven;
        } catch (const std::exception& ex) {
            broken += " " + kinds[i].name + ": " + ex.what();
        }
    }
    check(broken.empty(), "part " + std::to_string(part) + " of " + std::to_string(kStageParts) + ": " +
                              std::to_string(driven) + " of " + std::to_string(kinds.size()) +
                              " kinds of stage load and drive off" + broken);
}

}  // namespace

NFSU_TEST_DATA(career_playthrough) {
    const CareerData data = load_data(game_dir);
    const std::set<std::string> cars = drivable_cars(game_dir);
    for (int difficulty = 0; difficulty < 3; ++difficulty) {
        Career c(data.events, data.prices);
        c.new_game(data.start_car, difficulty, data.start_price);
        const Playthrough p = play(data, c, difficulty, cars);
        const std::string d = "Schwierigkeit " + std::to_string(difficulty) + ": ";
        check(p.stopped.empty() && c.finished(), d + "Finale gewonnen " + p.stopped);
        std::string missing;
        for (const CareerEvent& e : data.events)
            if (e.kind != 8 && c.status(e.id) != EventStatus::Won) missing += " " + std::to_string(e.id);
        check(missing.empty(), d + "jedes Event ausser Safety Races gewonnen" + missing);
        check(p.bad_setups == 0,
              d + "jede Etappe ergibt ein gültiges Rennen (" + std::to_string(p.stages) + " Etappen)");
        check(p.lowest_cash >= 0, d + "Bargeld nie negativ, tiefster Stand " + std::to_string(p.lowest_cash));
        std::printf("     %d Events, %d Etappen, %d Safety Races, Endstand %d\n", p.races, p.stages, p.safety,
                    int(c.cash()));
        Career again(data.events, data.prices);
        check(again.load(c.save()) && again.finished() && again.levels() == c.levels(), d + "Endstand lädt wieder");
    }
}

// Wer verliert, kommt trotzdem weiter: jedes Event beim ersten Versuch verloren, beim zweiten gewonnen.
NFSU_TEST_DATA(career_playthrough_with_losses) {
    const CareerData data = load_data(game_dir);
    Career c(data.events, data.prices);
    c.new_game(data.start_car, 1, data.start_price);
    std::set<uint32_t> tried;
    int losses = 0;
    while (!c.finished() && int(tried.size()) < 200) {
        const uint32_t chosen = c.next_event();
        if (!chosen) break;
        const CareerEvent& e = *c.event(chosen);
        c.start_event(chosen);
        CareerRun run(e, 1, career_entrants(e, c.car(), data.presets));
        const int place = tried.insert(chosen).second && !run.entrants().empty() && run.entrants().size() > 1 ? 2 : 1;
        for (;;) {
            run.record_stage(rows_with_player_at(run, place));
            if (!run.advance()) break;
        }
        const bool won = finish_career_run(c, run);
        losses += !won;
        if (!won) {
            if (c.status(chosen) != EventStatus::Lost)
                check(false, "Event " + std::to_string(chosen) + " nicht als verloren");
            c.refresh_open_events();
            if (c.status(chosen) != EventStatus::Open)
                check(false, "verlorenes Event " + std::to_string(chosen) + " bleibt offen");
        }
    }
    check(c.finished() && losses > 50, "mit " + std::to_string(losses) + " Niederlagen bis zum Finale");

    // Junkman (Event 7) verloren: es bleibt fahrbar. Event 8 öffnet noch nicht, weil die Karte 7 vor 8 wieder öffnet
    // (Reihenfolge des Originals).
    Career j(data.events, data.prices);
    j.new_game(data.start_car, 1, data.start_price);
    for (uint32_t id = 1; id <= 6; ++id) j.start_event(id), j.win_event(id, 1);
    j.refresh_open_events();
    j.start_event(7);
    j.quit_event(7);
    j.refresh_open_events();
    check(j.status(7) == EventStatus::Open && j.status(8) == EventStatus::Locked,
          "verlorenes Junkman-Event: 7 wieder offen, 8 wartet");
}

NFSU_TEST_DATA(career_all_stages_drive_1) {
    drive_stage_kinds(game_dir, 1);
}
NFSU_TEST_DATA(career_all_stages_drive_2) {
    drive_stage_kinds(game_dir, 2);
}
NFSU_TEST_DATA(career_all_stages_drive_3) {
    drive_stage_kinds(game_dir, 3);
}
NFSU_TEST_DATA(career_all_stages_drive_4) {
    drive_stage_kinds(game_dir, 4);
}
NFSU_TEST_DATA(career_all_stages_drive_5) {
    drive_stage_kinds(game_dir, 5);
}

// Reihenfolge und Käufe von Career::next_event.
NFSU_TEST_DATA(career_next_event) {
    const CareerData data = load_data(game_dir);
    Career c(data.events, data.prices);
    c.new_game(data.start_car, 1, data.start_price);
    check(c.next_event() == 1, "neue Karriere: zuerst Event 1");
    for (uint32_t id = 1; id <= 8; ++id) c.start_event(id), c.win_event(id, 1);
    const float cash = c.cash();
    check(c.next_event() == 9 && c.cash() == cash - 1500 && c.all_unlocked_upgrades_bought(),
          "vor dem Turnier 9 kauft next_event die drei Teile");
    for (uint32_t id = 1; id <= 113; ++id)
        if (c.event(id)) c.start_event(id), c.win_event(id, 1);
    check(c.next_event() == 0, "nach dem Finale ist nichts mehr offen");
}
