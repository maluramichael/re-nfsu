// Laufendes Karriere-Event (game/career_run.h, career_race.h): Turnierpunkte, Gesamtwertung, Sieg, nächste Etappe,
// Knöpfe nach dem Rennen und die Bildschirme dazu (frontend/post_race_screens.h).
#include <memory>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_renderer.h"
#include "frontend/post_race_screens.h"
#include "game/career.h"
#include "game/career_race.h"
#include "hud/hud.h"
#include "pilot_drive.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

CareerEvent synthetic(uint32_t kind, uint32_t mode, int stages) {
    CareerEvent e;
    e.id = 6;
    e.kind = kind;
    e.mode = mode;
    for (int s = 0; s < stages; ++s) e.stages.push_back({int16_t(1003 + s), 2, 0});
    e.time_limit[0] = e.time_limit[1] = e.time_limit[2] = 100.0f;
    e.purse[1] = 500;
    return e;
}

std::vector<CareerEntrant> four() {
    return {{0, "Player", "MIATA"}, {100, "a", "CIVIC"}, {101, "b", "GOLF"}, {102, "c", "NEON"}};
}

// Zeilen aus den ids in Zieleinlauf-Reihenfolge.
std::vector<StageRow> order(std::initializer_list<int> ids, int not_finished = -1) {
    std::vector<StageRow> rows;
    int place = 1;
    for (int id : ids) rows.push_back({id, place, id != not_finished, 90.0 + place}), ++place;
    return rows;
}

std::vector<PostRaceAction> actions(const CareerRun& run) {
    std::vector<PostRaceAction> a;
    for (const PostRaceButton& b : post_race_buttons(run)) a.push_back(b.action);
    return a;
}

}  // namespace

NFSU_TEST(career_tournament_points) {
    check(tournament_points(1) == 8 && tournament_points(2) == 6 && tournament_points(3) == 4 &&
              tournament_points(4) == 2 && tournament_points(0) == 8,
          "Punkte 8/6/4/2 (0x6ee3c4), Platz 0 wie Platz 1");
    CareerRun run(synthetic(1, 0, 3), 1, four());
    using A = PostRaceAction;
    run.record_stage(order({100, 0, 101, 102}));
    check(run.has_next_stage() && actions(run) == std::vector<A>{A::QuitTournament, A::Statistics, A::RestartEvent,
                                                                 A::RestartRace, A::NextRace},
          "Zwischenstand: fünf Knöpfe mit Next Race");
    check(!run.player_won(), "nach Etappe 1 noch nicht gewonnen");
    check(run.advance() && run.stage_index() == 1 && !run.stage_recorded(), "nächste Etappe");
    run.record_stage(order({101, 0, 100, 102}));
    run.advance();
    run.record_stage(order({0, 102, 100, 101}));
    // Spieler 6 + 6 + 8 = 20, a 8 + 4 + 4 = 16, b 4 + 8 + 2 = 14, c 2 + 2 + 6 = 10
    check(run.total_points(0) == 20 && run.total_points(100) == 16 && run.total_points(101) == 14 &&
              run.total_points(102) == 10,
          "Gesamtpunkte über drei Etappen");
    check(run.stage_points(0) == 8 && run.stage_points(102) == 6, "Punkte der laufenden Etappe");
    check(run.standings().front() == 0 && run.player_won(), "ohne Etappensieg 1 und 2 gewonnen nach Punkten");
    check(!run.has_next_stage() && !run.advance(), "nach der letzten Etappe keine weitere");
    check(actions(run) == std::vector<A>{A::Continue, A::Statistics, A::RestartEvent, A::RestartRace},
          "Turnierende: Continue, Statistics, Restart Tournament, Restart Race");
    run.restart_stage();
    check(!run.stage_recorded() && run.total_points(0) == 12 && run.player_won(),
          "restarting a race drops only this stage, the win stays");
    run.restart_event();
    check(run.stage_index() == 0 && run.total_points(0) == 0, "Turnier neu");

    // Gleichstand: stabile Sortierung, der Spieler steht zuerst in der Liste (0x5a2ab0).
    CareerRun tie(synthetic(1, 0, 2), 1, four());
    tie.record_stage(order({100, 0, 101, 102}));
    tie.advance();
    tie.record_stage(order({0, 100, 101, 102}));
    check(tie.total_points(0) == 14 && tie.total_points(100) == 14 && tie.player_won(), "Gleichstand: Spieler gewinnt");
    const std::vector<frontend::ResultRow> rows = frontend::tournament_rows(tie, true);
    check(rows.size() == 4 && rows[0].name == "Player" && rows[1].name == "a" && rows[1].total_points == 14,
          "Gesamtwertung nach Punkten");
    check(frontend::tournament_rows(tie, false)[1].name == "a", "Etappenwertung nach Platz");

    // Nicht im Ziel: keine nächste Etappe und kein Sieg, auch mit den meisten Punkten.
    CareerRun dnf(synthetic(1, 0, 2), 1, four());
    dnf.record_stage(order({0, 100, 101, 102}, 0));
    check(!dnf.has_next_stage() && !dnf.player_won(), "Etappe nicht beendet: Turnier verloren");
}

NFSU_TEST(career_single_event_win) {
    CareerRun run(synthetic(0, 0, 1), 1, four());
    check(!run.player_won(), "ohne Ergebnis nicht gewonnen");
    run.record_stage(order({100, 0, 101, 102}));
    check(!run.player_won(), "Platz 2 zählt nicht (nur Erster)");
    run.record_stage(order({0, 100, 101, 102}));
    check(run.player_won(), "Erster gewinnt");
    using A = PostRaceAction;
    check(actions(run) == std::vector<A>{A::Continue, A::Statistics, A::Restart}, "Einzelrennen: drei Knöpfe");
    check(post_race_buttons(run)[0].label == 0x2e4350c6u, "Beschriftung Continue");
    CareerRun junkman(synthetic(2, 4, 1), 1, {{0, "Player", "MIATA"}});
    junkman.record_stage({{0, 1, true, 100.0}});
    check(!junkman.player_won(), "Time-Trial: genau am Limit ist verloren (0x5a2f10: kleiner)");
    junkman.record_stage({{0, 1, true, 99.99}});
    check(junkman.player_won() && post_race_buttons(junkman)[0].label == 0x3d82312bu,
          "unter dem Limit: Collect Reward");
}

// A won event stays won over a restart (0x5a2c60 stage, 0x5a2ca0 event).
NFSU_TEST(career_restart_keeps_a_won_event) {
    CareerRun single(synthetic(0, 0, 1), 1, four());
    single.record_stage(order({100, 0, 101, 102}));
    single.restart_stage();
    check(!single.player_won(), "a restart of a lost race changes nothing");
    single.record_stage(order({0, 100, 101, 102}));
    single.restart_stage();
    single.record_stage(order({100, 0, 101, 102}));
    check(single.player_won(), "the rerun is lost, the win stays");

    const CareerEvent tournament = synthetic(1, 0, 2);
    CareerRun run(tournament, 1, four());
    run.record_stage(order({0, 100, 101, 102}));
    run.advance();
    run.record_stage(order({0, 100, 101, 102}));
    run.restart_event();
    Career career({tournament});
    check(run.stage_index() == 0 && !run.stage_recorded() && finish_career_run(career, run) &&
              career.status(6) == EventStatus::Won && career.cash() == tournament.purse[1],
          "leaving the restarted tournament books the win");
}

NFSU_TEST_DATA(career_post_race_screens) {
    const std::vector<frontend::FengPackage> packages = hud::load_ingame_packages(game_dir);
    const frontend::LanguageTable language =
        frontend::LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages\\English.bin")));
    const frontend::FengPackage* menu = frontend::find_package(packages, "PostRaceMenu.fng");
    const frontend::FengPackage* results = frontend::find_package(packages, "PostRaceResults.fng");
    check(menu && results, "PostRaceMenu.fng und PostRaceResults.fng in INGAMEB.BUN");
    if (!menu || !results) return;

    CareerRun run(synthetic(1, 0, 3), 1, four());
    run.record_stage(order({100, 0, 101, 102}));
    frontend::PackagePlayer p(*menu);
    p.update(2000);
    frontend::fill_post_race_menu(p, post_race_buttons(run));
    auto obj = [](const frontend::PackagePlayer& x, const std::string& n) {
        return x.package().find_object(frontend::feng_hash(n));
    };
    auto text = [&](const frontend::PackagePlayer& x, const std::string& n) {
        const int o = obj(x, n);
        return o < 0 ? std::u16string()
                     : frontend::object_text(x.package().objects[size_t(o)], x.state(size_t(o)), &language);
    };
    check(frontend::post_race_focused(p) == 4, "Fokus auf Next Race (Button5)");
    check(p.state(size_t(obj(p, "Button5"))).visible && !p.state(size_t(obj(p, "Button6"))).visible,
          "fünf Knöpfe sichtbar");
    // Button1 liegt unten, Button5 oben.
    p.move_focus(0, 1);
    check(frontend::post_race_focused(p) == 3, "runter: Restart Race");
    p.move_focus(0, 1);
    p.move_focus(0, 1);
    check(frontend::post_race_focused(p) == 0, "Statistics ist abgeschaltet und wird übersprungen: Quit Tournament");

    frontend::PackagePlayer r(*results);
    frontend::fill_post_race_results(r, frontend::tournament_rows(run, false), language);
    check(text(r, "Name1") == u"a" && text(r, "PointEarned_1") == u"Points Earned: 8" &&
              text(r, "TotalPoints_2") == u"Total Points: 6",
          "Etappenwertung mit Punkten");
    check(!r.state(size_t(obj(r, "Time1"))).visible && r.state(size_t(obj(r, "TotalPoints_4"))).visible,
          "Turnierseite ohne Zeiten");
    // Ab Zeile 2 ist "Lead<n>" das sichtbare Zeitfeld: dort steht auch "Knocked Out".
    frontend::PackagePlayer k(*results);
    frontend::fill_post_race_results(
        k,
        {{"a", "RX7", "1:00.00", "", ""}, {"b", "RX7", "1:01.00", "+0:01.00", ""}, {"c", "RX7", "Knocked Out", "", ""}},
        language);
    check(text(k, "Time1") == u"1:00.00" && text(k, "Lead2") == u"+0:01.00" && text(k, "Lead3") == u"Knocked Out",
          "Zeit, Abstand und Knocked Out in den sichtbaren Feldern");
}

// Rookie Tournament (Event 6) aus den Daten, alle drei Etappen mit dem Fahrer des Autopiloten (Über-Auto).
NFSU_TEST_DATA(career_tournament_drive) {
    const Fpu24 fpu;
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    Career career(load_career_events(frontb));
    career.new_game("MIATA", 1);
    const CareerEvent* e = career.event(6);
    check(e && e->kind == 1 && e->stages.size() == 3, "Event 6: Turnier mit drei Etappen");
    if (!e) return;
    CareerRun run(*e, 1, career_entrants(*e, "MIATA", load_car_presets(frontb)));
    career.start_event(6);
    int stages = 0;
    for (;;) {
        RaceSetup setup = career_race_setup(run, {});
        setup.over_car = nfsu::test::kOverCar;  // about the tournament, not about the driver
        check(setup.track_id == e->stages[size_t(stages)].track && setup.opponent_cars.size() == 3,
              "Etappe " + std::to_string(stages + 1) + ": Strecke und drei Gegner");
        ++stages;
        int attempt = 0;
        bool first = false;
        for (; attempt < nfsu::test::kAttempts && !first; ++attempt) {
            RaceSimulation sim(game_dir, setup);
            nfsu::test::drive_with_pilot(sim, 600, attempt);
            const std::vector<StageRow> rows = career_stage_rows(sim, run);
            for (const StageRow& row : rows)
                if (row.id == 0) first = row.finished && row.place == 1;
            if (first || attempt + 1 == nfsu::test::kAttempts) run.record_stage(rows);
        }
        check(first, "Etappe " + std::to_string(stages) + ": Autopilot als Erster im Ziel, Versuch " +
                         std::to_string(attempt));
        if (!run.advance()) break;
    }
    check(stages == 3 && run.total_points(0) == 24, "alle drei Etappen, 24 Punkte");
    const float before = career.cash();
    check(
        finish_career_run(career, run) && career.status(6) == EventStatus::Won && career.cash() == before + e->purse[1],
        "Turnier gewonnen, Preisgeld einmal");
}
