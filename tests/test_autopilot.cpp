// Menülogik des Autopiloten (autopilot/menu_pilot) auf den Originalpaketen ohne Grafik, nur mit Menütasten und
// Zeichen. Reiner Logiktest, was die Rennen angeht: ihre Ergebnisse sind hier vorgegeben (win_event). Den Fahrer
// prüfen career_tournament_drive, drag_career_pilot und drift_autopilot.
#include <cstdio>
#include <memory>
#include <string>

#include "assets/chunk.h"
#include "autopilot/autopilot.h"
#include "autopilot/menu_pilot.h"
#include "autopilot/race_pilot.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "fpu24.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "game/profiles.h"
#include "game/race_simulation.h"
#include "physics/vehicle.h"
#include "pilot_drive.h"
#include "temp_folder.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;
using nfsu::test::TempFolder;

namespace {

struct Menu {
    Career career;
    Profiles profiles;
    Settings settings;
    FrontEndFlow flow;
    autopilot::MenuPilot pilot;
    std::optional<CareerStart> start;
    int keys = 0;

    Menu(const std::string& game_dir, const std::string& folder)
        : career(load(game_dir)), profiles(folder), flow(FrontEndFlow::load(game_dir)) {
        flow.set_settings(&settings);
        flow.set_career(&career);
        flow.set_profiles(&profiles);
        pilot.set("Autopilot", 1);
        flow.update(3000);
    }

    static Career load(const std::string& game_dir) {
        const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
        return Career(load_career_events(frontb), load_upgrade_prices(frontb));
    }

    // Tasten wählen und drücken, bis done gilt. false: nach limit Tasten noch nicht.
    template <class Done>
    bool run(Done done, int limit = 400) {
        for (int i = 0; i < limit && !done(); ++i) {
            const autopilot::MenuStep step = pilot.step(flow, career);
            if (step.typed) flow.type_char(step.typed);
            if (step.key) flow.press(*step.key), ++keys;
            flow.update(300);
            if (flow.take_save_request()) profiles.save(career);
            if (auto s = flow.take_career_start()) start = s;
            if (!pilot.problem().empty()) break;
        }
        return done();
    }

    // Vorgegebenes Ergebnis, nur für diesen Logiktest.
    void win_up_to(uint32_t last) {
        for (uint32_t id = 1; id <= last; ++id)
            if (career.event(id)) career.start_event(id), career.win_event(id, 1);
        career.refresh_open_events();  // wie nach einem Rennen, bevor gespeichert wird
        profiles.save(career);
    }
};

// Prolog gewonnen (Vorgabe nur für diesen Logiktest), er wählt das erste Auto, dann Event 1 auf MEDIUM.
void first_car(Menu& m) {
    m.career.win_event(0, 1);
    m.start.reset();
    m.flow.open_underground_menu();
    check(m.run([&] { return m.start.has_value(); }) && m.start->event_id == 1 && m.start->difficulty == 1 &&
              !m.career.car().empty(),
          "erstes Auto gewählt, Event 1 auf MEDIUM " + m.pilot.problem());
}

// The GOLF as first car. Event 4 is the first drag: he trades to the MIATA in the garage, and back for the next race.
void car_per_race(Menu& m) {
    check(m.career.car() == "GOLF", "first car chosen on purpose: " + m.career.car());

    for (const auto& [event, car] : {std::pair<uint32_t, const char*>{4, "MIATA"}, {5, "GOLF"}}) {
        m.win_up_to(event - 2);
        // Won but not refreshed, as after a race: the map opens the next events, not the hub.
        m.career.start_event(event - 1), m.career.win_event(event - 1, 1);
        m.profiles.save(m.career);
        m.start.reset();
        m.flow.open_underground_menu();
        check(
            m.run([&] { return m.start.has_value(); }, 1500) && m.start->event_id == event && m.career.car() == car,
            "event " + std::to_string(event) + " in the " + car + ", not " + m.career.car() + " " + m.pilot.problem());
    }
}

bool all_fitted(const Career& career) {
    for (int path = 0; path < kUpgradePaths; ++path)
        for (int level = career.levels()[size_t(path)] + 1; level <= kUpgradeLevels; ++level)
            if (career.upgrade_bought(path, level)) return false;
    return true;
}

// A lost event is driven again with fewer parts, the next one with all of them (NFS-6534).
void parts_for_one_event(Menu& m) {
    m.win_up_to(9);
    const uint32_t event = autopilot::pick_event(m.career);
    m.pilot.fit_for(event, {});
    m.start.reset();
    m.flow.open_underground_menu();
    check(m.run([&] { return m.start.has_value(); }, 1500) && m.start->event_id == event &&
              m.career.levels() == std::array<int, 11>{},
          "event " + std::to_string(event) + " without parts " + m.pilot.problem());
    m.win_up_to(event);
    m.start.reset();
    m.flow.open_underground_menu();
    check(m.run([&] { return m.start.has_value(); }, 1500) && m.start->event_id != event && all_fitted(m.career),
          "all parts are back for the next one " + m.pilot.problem());
}

// Tournaments that ask for reputation stars.
void parts_for_stars(Menu& m) {
    // Turnier 14 verlangt einen Rufstern: er kauft Optikteile über CUSTOMIZE, VISUAL.
    m.win_up_to(13);
    m.start.reset();
    check(autopilot::wanted_stars(m.career) == 1 && m.career.car_stars() < 1.0f, "Event 14 verlangt einen Stern");
    m.flow.open_underground_menu();
    check(m.run([&] { return m.start.has_value(); }, 1500) && m.start->event_id == 14,
          "Optikteile im Menü gekauft, dann Event 14 " + m.pilot.problem());
    check(m.career.car_stars() >= 1.0f && !autopilot::wanted_stars(m.career),
          "Rufsterne " + std::to_string(m.career.car_stars()) + " mit Bargeld " + std::to_string(int(m.career.cash())));

    // Turnier 30 verlangt zwei Sterne: dafür braucht er auch Felgen.
    m.win_up_to(29);
    m.start.reset();
    m.flow.open_underground_menu();
    const bool started = m.run([&] { return m.start.has_value(); }, 3000);
    check(started && m.start->event_id == 30 && m.career.car_stars() >= 2.0f,
          "zwei Sterne, dann Event 30 (" + std::to_string(m.career.car_stars()) + " Sterne) " + m.pilot.problem());
}

}  // namespace

NFSU_TEST_DATA(autopilot_menus) {
    const TempFolder dir("nfsu_test_autopilot");
    Menu m(game_dir, dir.path());

    check(m.run([&] { return m.start.has_value(); }),
          "vom Profilbildschirm über Namenseingabe, Hauptmenü, Karte und Briefing zum ersten Rennen " +
              m.pilot.problem());
    check(m.profiles.current() == "Autopilot" && m.start && m.start->event_id == 0 && m.start->difficulty == 1,
          "Profil angelegt, Prolog (Event 0)");

    first_car(m);
    car_per_race(m);

    // Nach einem Event: abmelden, Profil neu laden, gleicher Stand.
    m.win_up_to(1);
    m.flow.open_underground_menu();
    m.pilot.request_reload();
    std::optional<bool> same;
    // Das Ergebnis lässt sich nur einmal abholen, run fragt öfter.
    const auto answered = [&] {
        if (!same) same = m.pilot.take_reload_result();
        return same.has_value();
    };
    check(m.run(answered) && *same, "abgemeldet, neu geladen, Stand gleich");

    // Vor dem Turnier 9 kauft er die freien Teile im Menü.
    m.win_up_to(8);
    m.start.reset();
    const float cash = m.career.cash();
    check(autopilot::missing_upgrade(m.career).has_value(), "nach Event 8 gibt es neue Teile");
    m.flow.open_underground_menu();
    check(m.run([&] { return m.start.has_value(); }) && m.start->event_id == 9,
          "über CUSTOMIZE einkaufen, dann Event 9 " + m.pilot.problem());
    check(m.career.cash() < cash && !autopilot::missing_upgrade(m.career) && m.career.all_unlocked_upgrades_bought(),
          "Teile im Shop bezahlt");

    parts_for_one_event(m);

    parts_for_stars(m);

    // Nach dem Finale: Glückwunsch, OPTIONS, CREDITS bis zur letzten Zeile.
    m.win_up_to(113);
    m.flow.open_underground_menu();
    check(m.run([&] { return m.pilot.credits_seen(); }, 6000), "Abspann erreicht " + m.pilot.problem());
    check(m.pilot.finale_seen() && m.flow.credits().line_count() > 100,
          "Glückwunsch gesehen, " + std::to_string(m.flow.credits().line_count()) + " Zeilen");
}

// Tempo und Filme beim Zuschauen (Settings::pace und watch_films).
NFSU_TEST(autopilot_viewing_pace) {
    autopilot::Scene film;
    film.movie = true;
    autopilot::Autopilot test_run{autopilot::Settings{}};
    check(test_run.update(film, 0.6f).key.has_value(), "Prüflauf: überspringt den Film nach 0,5 s");
    autopilot::Settings watching;
    watching.pace = 4;
    watching.watch_films = true;
    autopilot::Autopilot viewer{watching};
    check(!viewer.update(film, 0.6f).key.has_value(), "Zuschauen: viermal so lange bis zur Taste");
    check(viewer.update(film, 1.5f).key.has_value(), "Intro vor dem ersten Menü wird trotzdem übersprungen");
}

// A race without progress: he restarts it with the keys of a player, through the question of the pause menu.
NFSU_TEST_DATA(autopilot_restarts_through_pause) {
    const Fpu24 fpu;
    RaceSetup setup;
    setup.track_id = 1001;
    RaceSimulation sim(game_dir, setup);
    for (int i = 0; i < 60 * 30 && sim.race().state() != RaceState::Running; ++i) sim.update(1.0f / 60);
    const LanguageTable language = LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    Settings settings;
    PauseMenu menu(PauseMenu::load_packages(game_dir), language, settings, {});
    autopilot::Autopilot pilot{autopilot::Settings{}};
    autopilot::Scene scene;
    scene.race = &sim;
    for (int s = 0; s < 200 && !scene.pause; ++s)  // the simulation stands still, so the car makes no progress
        if (pilot.update(scene, 1.0f).escape) scene.pause = &menu;
    check(scene.pause != nullptr, "he pauses the race that does not go on");
    PauseAction action = PauseAction::None;
    for (int i = 0; i < 20 && action == PauseAction::None; ++i) {
        const autopilot::Input in = pilot.update(scene, 0.5f);
        if (in.key) menu.press(*in.key);
        if (in.escape) menu.escape();
        menu.update(500);
        action = menu.take_action();
    }
    check(action == PauseAction::Restart && pilot.tally().repeated == 1, "and restarts it");
}

namespace {

enum class Way { Forward, Backward };

struct CrestCase {
    int track = 0;
    Way way = Way::Forward;
    Vec3 lo{}, hi{};  // Fenster hinter der Kuppe
    float limit = 0;  // höchste Lage des Serienautos plus Spiel
    const char* name = "";
};

// Höchste Lage des Über-Autos im Fenster; -1, wenn das Auto nicht durchkommt.
float flight_height(const std::string& game_dir, const CrestCase& spot) {
    struct Source final : InputSource {
        ActionState state;
        void poll(ActionState& s) override { s = state; }
    };
    RaceSetup setup;
    setup.track_id = spot.track;
    setup.reverse = spot.way == Way::Backward;
    setup.player_car = "GOLF";
    setup.upgrades = UpgradeSpec::all(3);
    setup.over_car = test::kOverCar;
    RaceSimulation sim(game_dir, setup);
    const Vehicle& car = *sim.racer(0).vehicle;
    autopilot::RacePilot pilot(sim);
    PlayerInput input;
    auto source = std::make_unique<Source>();
    Source* wheel = source.get();
    input.add_source(std::move(source));
    input.set_automatic(true);
    float highest = -1;
    for (int i = 0; i < 60 * 120; ++i) {
        wheel->state = pilot.drive(1.0f / 60);
        input.update();
        sim.set_player_controls(input.controls());
        sim.update(1.0f / 60);
        sim.take_events();
        const Vec3 p = car.position();
        if (p.x > spot.lo.x && p.x < spot.hi.x && p.y > spot.lo.y && p.y < spot.hi.y && p.z > spot.lo.z)
            highest = (std::max)(highest, p.z);
    }
    return highest;
}

}  // namespace

// #4008, #4013: An drei Kuppen flog das Über-Auto, wo das Serienauto am Boden bleibt: durch das Gebäude hinter der
// Baustellenrampe und mit der Verfolgerkamera durch Rohre und Brückenträger. Der Autopilot geht vorher vom Gas.
NFSU_TEST_DATA(autopilot_construction_ramp) {
    const Fpu24 fpu;
    const CrestCase spots[] = {
        {1006, Way::Backward, {540, -100, 35}, {680, -55, 0}, 58.0f, "Baustellenrampe 1006 rueckwaerts"},
        {1002, Way::Forward, {870, -640, 0}, {890, -580, 0}, 28.0f, "Kuppe vor den Traegern 1002"},
        {1102, Way::Backward, {1570, -300, 0}, {1600, -250, 0}, 68.0f, "Rampe 1102 rueckwaerts"},
    };
    for (const CrestCase& spot : spots) {
        const float z = flight_height(game_dir, spot);
        std::printf("     %s: hoechstens z %.1f\n", spot.name, z);
        check(z >= 0 && z < spot.limit, spot.name);
    }
}
