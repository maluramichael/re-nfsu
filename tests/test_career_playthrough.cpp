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
#include "game/career.h"
#include "game/career_race.h"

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

// Kauft alle freien, fehlenden Teile; false, wenn das Geld nicht für alle reicht (dann wird gekauft, was geht).
bool buy_all(Career& c) {
    bool all = true;
    for (int path = 0; path < kUpgradePaths; ++path)
        for (int level = 1; level <= kUpgradeLevels; ++level)
            if (c.upgrade_unlocked(path, level) && !c.upgrade_bought(path, level))
                all = c.buy_upgrade(path, level) == Purchase::Bought && all;
    return all;
}

struct Playthrough {
    int races = 0, stages = 0, safety = 0, lowest_cash = 1 << 30, bad_setups = 0;
    std::string stopped;  // leer = bis zum Finale
};

// Spielt die Karriere: immer das kleinste fahrbare Event, ein Safety Race, wenn eines offen ist.
Playthrough play(const CareerData& data, Career& c, int difficulty, const std::set<std::string>& cars) {
    Playthrough p;
    while (!c.finished() && p.races < 400) {
        c.refresh_open_events();
        uint32_t chosen = 0;
        for (uint32_t id : c.open_events())
            if (c.event(id)->kind == 8) chosen = id;
        for (size_t i = 0; !chosen && i < c.open_events().size(); ++i) {
            const uint32_t id = c.open_events()[i];
            if (c.entry_lock(id) == EntryLock::Upgrades) buy_all(c);
            if (c.entry_lock(id) == EntryLock::None) chosen = id;
        }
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
        check(p.bad_setups == 0, d + "jede Etappe ergibt ein gültiges Rennen (" + std::to_string(p.stages) + " Etappen)");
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
        c.refresh_open_events();
        uint32_t chosen = 0;
        for (uint32_t id : c.open_events()) {
            if (c.entry_lock(id) == EntryLock::Upgrades) buy_all(c);
            if (c.entry_lock(id) == EntryLock::None) {
                chosen = id;
                break;
            }
        }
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
            if (c.status(chosen) != EventStatus::Lost) check(false, "Event " + std::to_string(chosen) + " nicht als verloren");
            c.refresh_open_events();
            if (c.status(chosen) != EventStatus::Open) check(false, "verlorenes Event " + std::to_string(chosen) + " bleibt offen");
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

// Jede Kombination aus Strecke, Richtung und Rennart, die die Karriere verlangt, einmal wirklich fahren (Prüfpilot):
// Das Rennen lädt, der Spieler kommt ins Ziel, die Ergebniszeilen sind vollständig.
NFSU_TEST_DATA(career_all_stages_drive) {
    const CareerData data = load_data(game_dir);
    std::map<std::tuple<int, int, int>, std::pair<const CareerEvent*, int>> combos;
    for (const CareerEvent& e : data.events)
        for (size_t s = 0; s < e.stages.size(); ++s)
            combos.emplace(std::make_tuple(int(e.stages[s].track), int(e.stages[s].reverse), int(e.mode)),
                           std::make_pair(&e, int(s)));
    int driven = 0;
    std::string broken;
    for (const auto& [key, at] : combos) {
        const auto& [track, reverse, mode] = key;
        const std::string name = std::to_string(track) + (reverse ? "r" : "") + "/Art " + std::to_string(mode) +
                                 " (Event " + std::to_string(at.first->id) + ")";
        try {
            CareerRun run(*at.first, 1, career_entrants(*at.first, data.start_car, data.presets));
            for (int s = 0; s < at.second; ++s) {
                run.record_stage(rows_with_player_at(run, 1));
                run.advance();
            }
            RaceSetup setup = career_race_setup(run, {});
            setup.test_pilot = true;
            setup.pilot_speed = 70;
            setup.laps = 1;  // eine Runde reicht: Start, Route, Ziel
            RaceSimulation sim(game_dir, setup);
            for (int i = 0; i < 60 * 400 && !sim.race().racer(0).finished; ++i) sim.update(RaceSimulation::kStep);
            const std::vector<StageRow> rows = career_stage_rows(sim, run);
            if (!sim.race().racer(0).finished || rows.size() != run.entrants().size()) broken += " " + name;
            ++driven;
        } catch (const std::exception& ex) {
            broken += " " + name + ": " + ex.what();
        }
    }
    check(broken.empty(), std::to_string(driven) + " von " + std::to_string(combos.size()) +
                              " Etappenarten laden und kommen ins Ziel" + broken);
}
