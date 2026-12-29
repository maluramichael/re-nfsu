// Style-Punkte (game/style_points) gegen die Regeln in docs/module-garage.md: Posten, Auslöser, Verbuchung, Anzeige.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/race_results.h"
#include "game/career.h"
#include "game/career_run.h"
#include "game/race_simulation.h"
#include "game/style_points.h"
#include "hud/hud.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

// Selbst gewählte Zeilen (nicht die des Spiels): einmalige Posten geben 100, laufende 100 je Sekunde ab 20 Rohpunkten.
std::vector<StyleItemDesc> test_rows() {
    std::vector<StyleItemDesc> rows(kStyleItems);
    for (StyleItemDesc& d : rows) {
        d.modes = 15;
        d.rate = 100;
    }
    for (const int i :
         {style_item::kBonusZone, style_item::kPowerslide, style_item::kHangTime, style_item::kDrafting}) {
        StyleItemDesc& d = rows[size_t(i)];
        d.continuous = true;
        d.min_time = 0.2f;
        d.abort_time = 0.2f;
        d.limit = 20;
    }
    rows[style_item::kNearMiss].max_level = rows[style_item::kCleanSection].max_level = 3;
    rows[style_item::kNearMiss].level_step = rows[style_item::kCleanSection].level_step = 1;
    for (const int i : {style_item::kHitTraffic, style_item::kWallImpact}) rows[size_t(i)].rate = -100;
    for (const int i : {style_item::kHitTraffic, style_item::kWallImpact}) rows[size_t(i)].limit = -20;
    for (const int i : {style_item::kTotaled, style_item::kBlownEngine}) rows[size_t(i)].rate = -1;
    for (const int i : {style_item::kVictory, style_item::kCleanRace, style_item::kTimeBonus, style_item::kNosPurge})
        rows[size_t(i)].max_count = 1;
    rows[style_item::kFirstMilestone].name = 77;
    for (int k = 0; k < 7; ++k) rows[size_t(style_item::kFirstMilestone + k)].min_time = 1000.0f * float(k + 1);
    return rows;
}

// Ein Auto, das geradeaus nach +x fährt.
struct Driver {
    StylePoints style;
    StyleFrame f;

    explicit Driver(StyleMode mode = StyleMode::Circuit) : style(test_rows(), mode) {
        f.dt = kDt;
        f.now = 10;
        f.running = true;
        f.race_time = 10;
        f.car.forward = {1, 0, 0};
        f.car.velocity = {30, 0, 0};
        f.speed = f.forward_speed = 30;
        step();
    }
    void step() {
        f.now += kDt;
        f.race_time += kDt;
        style.update(f);
    }
    void run(float seconds) {
        const long steps = std::lround(seconds / kDt);
        for (long i = 0; i < steps; ++i) step();
    }
};

// Ein Auto zieht entgegen oder vorbei: von x = +25 bis -25 mit 50 m/s relativ, side m daneben.
void pass(Driver& d, float side) {
    StyleCar other;
    other.id = 7;
    other.forward = {-1, 0, 0};
    other.velocity = {-20, 0, 0};
    for (int i = 0; i < 60; ++i) {  // 50 m in 1 s
        other.position = {25.0f - 50.0f * kDt * float(i), side, 0};
        d.f.others = {other};
        d.step();
    }
    d.f.others.clear();
    d.step();
}

bool noticed(const std::vector<StyleNotice>& notices, int item, bool banked) {
    return std::any_of(notices.begin(), notices.end(),
                       [&](const StyleNotice& n) { return n.item == item && n.banked == banked; });
}

}  // namespace

NFSU_TEST(style_continuous_and_single_items) {
    Driver d;
    // Powerslide: 0.2 rad bei 30 m/s gibt Stärke 30 * 0.2 / 20 = 0.3, also 30 Punkte je Sekunde.
    d.f.slip = 0.2f;
    d.run(2.0f);
    check(d.style.total() == 0 && noticed(d.style.take_notices(), style_item::kPowerslide, false),
          "laufender Powerslide meldet sich und ist noch nicht gutgeschrieben");
    d.f.slip = 0;
    d.run(0.5f);
    const int slide = d.style.points(style_item::kPowerslide);
    check(slide >= 57 && slide <= 63 && d.style.total() == slide,
          "2 s Powerslide, nach der Pause gutgeschrieben: " + std::to_string(slide));
    // Zu kurz: unter der Rohsumme 20 verfällt er.
    d.f.slip = 0.2f;
    d.run(0.4f);
    d.f.slip = 0;
    d.run(0.5f);
    check(d.style.points(style_item::kPowerslide) == slide, "kurzes Rutschen zählt nicht");
    // Unter 25 m/s oder mit einem Rad in der Luft gar nicht.
    d.f.slip = 0.4f;
    d.f.speed = d.f.forward_speed = 20;
    d.run(1.0f);
    d.f.speed = d.f.forward_speed = 30;
    d.f.wheels_on_ground = 3;
    d.run(1.0f);
    check(d.style.points(style_item::kPowerslide) == slide, "Powerslide braucht Tempo und vier Räder am Boden");
}

NFSU_TEST(style_sections_laps_and_collisions) {
    Driver d;
    auto section = [&](int n) {
        d.f.checkpoint = n;
        d.step();
        d.step();
        return d.style.points(style_item::kCleanSection);
    };
    check(section(0) == 0, "Abschnitt 0 steht schon bei LOS, ohne Überfahrt");
    const int a = section(1), b = section(2), c = section(3), e = section(4);
    check(a == 100 && b == 300 && c == 600 && e == 900,
          "saubere Abschnitte mit Stufe 1, 2, 3, 3: " + std::to_string(e));
    // Stoß über 10: der nächste Abschnitt stellt nur zurück, danach wieder ab Stufe 1.
    d.f.impact = 12;
    d.step();
    d.f.impact = 0;
    const int after = section(5), again = section(6);
    check(after == 900 && again == 1000, "nach dem Stoß setzt ein Abschnitt aus: " + std::to_string(again));
    d.f.lap = 1;
    d.f.position = 1;
    d.step();
    check(d.style.points(style_item::kCleanLap) == 0 && d.style.points(style_item::kLeadLap) == 100,
          "Führungsrunde nach einem Stoß: Führung ja, saubere Runde nein");
    d.f.lap = 2;
    d.step();
    check(d.style.points(style_item::kCleanLap) == 100, "die nächste Runde ist wieder sauber");
}

NFSU_TEST(style_near_miss_and_traffic) {
    Driver d;
    pass(d, 2.8f);  // 0.8 m Luft
    check(d.style.points(style_item::kNearMiss) == 100, "knapp vorbei");
    pass(d, 2.8f);
    check(d.style.points(style_item::kNearMiss) == 300, "das zweite Mal zählt doppelt");
    pass(d, 5.0f);
    check(d.style.points(style_item::kNearMiss) == 300, "3 m Luft sind nicht knapp");
    pass(d, 1.5f);  // Berührung der Grundflächen
    check(d.style.points(style_item::kNearMiss) == 300, "mit Berührung gibt es nichts");
    // Verkehrstreffer: Stärke Stoß / 40, Abzug erst ab der Grenze, und die Kette beginnt von vorn.
    d.f.impact = d.f.car_impact = d.f.traffic_impact = 6;
    d.step();
    check(d.style.points(style_item::kHitTraffic) == 0, "leichter Treffer unter der Grenze");
    d.f.impact = d.f.car_impact = d.f.traffic_impact = 20;
    d.step();
    d.f.impact = d.f.car_impact = d.f.traffic_impact = 0;
    d.step();
    check(d.style.points(style_item::kHitTraffic) == -50 && d.style.total() == 250, "Verkehrstreffer zieht ab");
    d.run(1.0f);
    pass(d, 2.8f);
    check(d.style.points(style_item::kNearMiss) == 400, "nach dem Treffer wieder Stufe 1");
}

NFSU_TEST(style_air_spin_draft_shortcut_purge) {
    Driver d;
    d.f.wheels_on_ground = 0;
    d.f.height = 1.5f;
    d.run(1.0f);
    d.f.wheels_on_ground = 4;
    d.f.height = 0;
    d.run(0.5f);
    const int air = d.style.points(style_item::kHangTime);
    check(air >= 95, "1 s in der Luft");
    d.f.wheels_on_ground = 0;
    d.f.height = 5;
    d.run(1.0f);
    d.style.car_reset();
    d.f.wheels_on_ground = 4;
    d.f.height = 0;
    d.run(0.5f);
    check(d.style.points(style_item::kHangTime) == air, "ein zurückgesetzter Sturz zählt nicht");

    d.f.yaw_rate = 3.0f;
    for (int i = 0; i < 130; ++i) {
        d.f.heading += 3.0f * kDt;
        d.step();
    }
    d.f.yaw_rate = 0;
    d.step();
    check(d.style.points(style_item::kFullSpin) == 100, "ein 360");

    StyleCar ahead;
    ahead.position = {10, 0, 0};
    ahead.velocity = {30, 0, 0};
    check(style_draft({0, 0, 0}, ahead) > 0.5f && style_draft({20, 0, 0}, ahead) == 0 &&
              style_draft({10, 8, 0}, ahead) == 0 && style_draft({-60, 0, 0}, ahead) == 0,
          "Windschatten nur dicht dahinter");
    d.f.others = {ahead};
    d.run(1.0f);
    d.f.others.clear();
    d.run(0.5f);
    check(d.style.points(style_item::kDrafting) > 40, "im Windschatten");

    d.f.shortcut = 3;
    d.run(0.5f);
    d.f.shortcut = -1;
    d.step();
    d.f.shortcut = 3;
    d.run(0.5f);
    check(d.style.points(style_item::kShortcut) == 100, "jede Abkürzung einmal");

    Driver start;
    start.f.running = false;
    start.f.purge = true;
    start.run(0.2f);
    start.f.purge = false;
    start.step();
    start.f.purge = true;
    start.step();
    check(start.style.points(style_item::kNosPurge) == 100, "Nitro vor dem Start einmal");
}

NFSU_TEST(style_gap_between_cars) {
    StyleCar a, b;
    a.forward = {1, 0, 0};
    b.forward = {0, 1, 0};
    b.position = {5, 0, 0};
    // a reicht bis x = 2.3, b quer dazu bis x = 4.
    check(std::fabs(style_gap(a, b) - 1.7f) < 1e-3f, "Abstand zweier Grundflächen: " + std::to_string(style_gap(a, b)));
    b.position = {3, 0, 0};
    check(style_gap(a, b) == 0, "Überlappung ist Abstand 0");
}

NFSU_TEST(style_finish_and_modes) {
    Driver d;
    StyleFinish f;
    f.lap = f.lap_target = 2;
    f.place = 1;
    f.racers = 4;
    d.style.finish(f);
    check(d.style.finished() && d.style.points(style_item::kVictory) == 100 &&
              d.style.points(style_item::kCleanRace) == 100,
          "Sieg und sauberes Rennen");
    const int total = d.style.total();
    d.f.slip = 0.4f;
    d.run(1.0f);
    d.style.finish(f);
    check(d.style.total() == total, "nach dem Ziel ändert sich nichts mehr");
    check(!d.style.lines().empty() && d.style.lines().front().points != 0, "Zeilen der Abrechnung");

    Driver alone;
    StyleFinish t;
    t.place = 1;
    t.racers = 1;
    t.time_limit = 100;
    t.finish_time = 97;
    t.lap_target = 2;  // nicht alle Runden: kein sauberes Rennen
    alone.style.finish(t);
    check(alone.style.points(style_item::kTimeBonus) == 300 && alone.style.points(style_item::kVictory) == 0,
          "Zeitfahrt: Bonus je gesparter Sekunde, kein Sieg");

    Driver drag(StyleMode::Drag);
    pass(drag, 2.8f);
    StyleFinish broken;
    broken.racers = 4;
    broken.retired = 7;
    drag.style.finish(broken);
    check(drag.style.points(style_item::kNearMiss) == 100 && drag.style.total() == 0,
          "Totalschaden nimmt alle Punkte wieder");

    std::vector<StyleItemDesc> rows = test_rows();
    rows[style_item::kVictory].modes = uint8_t(StyleMode::Circuit);
    StylePoints sprint(rows, StyleMode::Sprint);
    StyleFinish win;
    win.place = 1;
    win.racers = 4;
    sprint.finish(win);
    check(sprint.points(style_item::kVictory) == 0, "Posten nur in seinen Rennarten");
}

NFSU_TEST(style_drift_extras) {
    Driver d(StyleMode::Drift);
    d.f.drift.valid = d.f.drift.gaining = true;
    d.f.drift.current = 1500;
    d.step();
    d.step();
    check(d.style.points(style_item::kFirstMilestone) == 100, "erster Meilenstein");
    check(d.style.take_milestone() == 77 && d.style.take_milestone() == 0, "its text goes to the display once");
    d.f.drift.current = 2500;
    d.step();
    d.step();
    check(d.style.points(style_item::kFirstMilestone + 1) == 100, "zweiter Meilenstein");
    // Pendeln: weit nach links, dann nach rechts.
    d.f.slip = 0.5f;
    d.step();
    d.f.slip = -0.3f;
    d.step();
    d.step();
    check(d.style.points(style_item::kChainedDrift) == 100, "Pendeln");
    d.f.drift.valid = false;
    d.f.drift.hit = 8;
    d.f.drift.wall = true;
    d.step();
    d.f.drift.hit = 0;
    d.step();
    check(d.style.points(style_item::kWallImpact) == -800, "Wandstoß zieht ab");
}

NFSU_TEST(style_booking_and_save) {
    check(style_award(1200) == 1200 && style_award(1200, 2.7f) == 2400 && style_award(1200, 0) == 1200 &&
              style_award(-300) == 0,
          "Faktor mindestens 1, abgerundet, nie ein Abzug im Profil");
    const std::vector<StyleReward> rewards = {{500, StyleRewardKind::VinylGroup, 1, 11},
                                              {1500, StyleRewardKind::Vinyl, 2, 22},
                                              {9000, StyleRewardKind::Vinyl, 3, 33}};
    Career career({}, {});
    check(book_style_points(career, rewards, 600).size() == 1 && career.style_points() == 600,
          "erste Schwelle erreicht");
    const std::vector<StyleReward> next = book_style_points(career, rewards, 900);
    check(next.size() == 1 && next[0].name == 22 && career.style_points() == 1500, "genau auf der Schwelle zählt");
    check(book_style_points(career, rewards, 0).empty(), "ohne Punkte nichts Neues");
    Career loaded({}, {});
    check(loaded.load(career.save()) && loaded.style_points() == 1500 && !loaded.active(),
          "Punkte ohne begonnene Karriere bleiben im Spielstand");
}

NFSU_TEST_DATA(style_table_from_game_data) {
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    const std::vector<StyleItemDesc> items = load_style_items(globalb);
    const frontend::LanguageTable language =
        frontend::LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    auto name = [&](int i) {
        const std::u16string* s = language.find(items[size_t(i)].name);
        return s ? frontend::to_utf8(*s) : std::string();
    };
    check(items.size() == size_t(kStyleItems) && name(style_item::kPowerslide) == "POWERSLIDE" &&
              name(style_item::kNearMiss) == "NEAR MISS" && name(style_item::kVictory) == "VICTORY" &&
              name(style_item::kBlownEngine) == "BLOWN ENGINE",
          "Namen der Posten: " + name(style_item::kPowerslide) + ", " + name(style_item::kNearMiss));
    bool drift_only = true, never = true;
    for (int i = 0; i <= 10; ++i) drift_only = drift_only && items[size_t(i)].modes == uint8_t(StyleMode::Drift);
    for (const int i : {21, 23, 24}) never = never && items[size_t(i)].modes == 0;
    check(drift_only && never, "Posten 0..10 nur im Drift, 21, 23 und 24 nie");
    for (const StyleReward& r : load_style_rewards(globalb))
        if (!language.find(r.name)) {
            check(false, "Belohnung ohne Sprachtext");
            break;
        }
}

// Ein ganzes Rennen ohne Grafik: Punkte entstehen, im Ziel wird abgerechnet.
NFSU_TEST_DATA(style_race_sim) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    setup.traffic_level = 1;
    RaceSimulation sim(game_dir, setup);
    for (int i = 0; i < 60 * 400 && !sim.style().finished(); ++i) sim.update(RaceSimulation::kStep);
    check(sim.style().finished() && sim.race().racer(0).finished, "Rennen zu Ende und abgerechnet");
    std::printf("     1001: Platz %d, Style %d:", sim.race().racer(0).finish_place, sim.style().total());
    int sum = 0;
    for (const StyleLine& l : sim.style().lines()) {
        std::printf(" %d=%d", l.item, l.points);
        sum += l.points;
    }
    std::printf("\n");
    check(sum == sim.style().total() && sim.style().total() > 0, "Summe der Posten ist die Stil-Summe");

    // Alone on the sprint 1102 the AI drives the first section without a hit. Opponents would bump into it.
    RaceSetup other = setup;
    other.track_id = 1102;
    other.opponent_cars.clear();
    other.traffic_level = 0;
    RaceSimulation sprint(game_dir, other);
    for (int i = 0; i < 60 * 400 && !sprint.style().finished(); ++i) sprint.update(RaceSimulation::kStep);
    check(sprint.style().finished() && sprint.style().points(style_item::kCleanSection) > 0,
          "saubere Abschnitte im Rennen: " + std::to_string(sprint.style().points(style_item::kCleanSection)));

    // Nitrotaste im Countdown, mit eingebautem Nitro.
    setup.autodrive = false;
    setup.tune = 1;
    RaceSimulation waiting(game_dir, setup);
    VehicleControls purge;
    purge.nitrous = true;
    waiting.set_player_controls(purge);
    for (int i = 0; i < 10; ++i) waiting.update(RaceSimulation::kStep);
    check(waiting.race().state() == RaceState::Countdown && waiting.style().points(style_item::kNosPurge) > 0,
          "Nitro im Countdown gezählt");
}

// Anzeige im Rennen (HudStylePoints) und die Seiten danach auf den echten Paketen.
NFSU_TEST_DATA(style_screens) {
    const std::vector<frontend::FengPackage> packages = hud::load_ingame_packages(game_dir);
    hud::HudModel model(hud::single_race_package(packages));
    hud::HudState s;
    s.style = true;
    model.update(s, kDt);
    const hud::HudScreen& screen = model.screen();
    auto shown = [&](const char* n) { return screen.find(n) >= 0 && screen.visible(screen.find(n)); };
    check(shown("SP_DATA") && !shown("SP_Trick_Point"), "Summe sichtbar, noch keine Meldung");
    s.style_total = 250;
    s.style_notes = {{style_item::kNearMiss, 0xe3fa9491, 100, 2, false, false, true}};
    model.update(s, kDt);
    check(shown("SP_Trick_Point") && shown("SP_Trick_Type"), "Meldung erscheint");
    s.style_notes.clear();
    for (int i = 0; i < 70; ++i) model.update(s, kDt);
    check(!shown("SP_Trick_Point"), "und verschwindet nach 1 s");

    const frontend::LanguageTable language =
        frontend::LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    const RaceSimulation sim(game_dir, setup);
    std::unique_ptr<frontend::PackagePlayer> player;
    std::string package;
    const frontend::ResultsFlow::ShowScreen show = [&](const std::string& name) {
        const frontend::FengPackage* p = frontend::find_package(packages, name);
        check(p != nullptr, name + " in INGAMEB.BUN");
        package = name;
        player = p ? std::make_unique<frontend::PackagePlayer>(*p) : nullptr;
        return player.get();
    };
    frontend::StyleResult style;
    style.rows = {{0xd33186ad, 400}, {0xe3fa9491, 4800}};
    style.thresholds = {5000, 21500};
    style.unlocked = {0x93a4f982};
    check(style.sum() == 5200 && std::fabs(frontend::style_bar_ratio(style, 2500) - 0.5f) < 1e-4f &&
              frontend::style_bar_ratio(style, 30000) == 1.0f,
          "Balken: Punktestand durch die nächste Schwelle");
    frontend::ResultsFlow flow(show, sim, nullptr, {language});
    flow.set_style(style);
    frontend::ResultsKeys accept;
    accept.accept = true;
    check(!flow.update(accept, kDt) && flow.page() == frontend::ResultsFlow::Page::Style &&
              package == "StyleAnimator.fng",
          "nach dem Ergebnis die Style-Punkte");
    check(!flow.update(accept, kDt) && flow.page() == frontend::ResultsFlow::Page::Style, "Taste: ans Ende");
    const int total = player->package().find_object(frontend::feng_hash("TotalPointsAnimate"));
    check(total >= 0 && player->state(size_t(total)).text == u"5200", "Rennsumme in der Endansicht");
    check(
        !flow.update(accept, kDt) && flow.page() == frontend::ResultsFlow::Page::Reward && package == "RewardPopup.fng",
        "dann der Hinweis auf die Freischaltung");
    const int blurb = player->package().find_object(frontend::feng_hash("RewardBlurbString"));
    check(blurb >= 0 && frontend::to_utf8(player->state(size_t(blurb)).text).find("Tear Level 1") != std::string::npos,
          "Text nennt die Belohnung");
    const std::optional<frontend::ResultsExit> exit = flow.update(accept, kDt);
    check(exit && *exit == frontend::ResultsExit::Menu && !flow.restarted(), "danach zurück ins Menü");
}
