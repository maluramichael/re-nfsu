// Best times per track (game/race_records.h): rules of the original, save and reload in the profile, the text of the
// track selection and a driven race that sets one.
#include <cmath>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "game/profiles.h"
#include "game/race_simulation.h"
#include "temp_folder.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;
using nfsu::test::TempFolder;

namespace {
constexpr bool kForward = false, kReverse = true;

Career empty_career() {
    return Career(std::vector<CareerEvent>{});
}

int shown_value(const Career& c, int track, bool reverse = kForward) {
    const auto r = c.records().shown(track, reverse);
    return r ? r->value : -1;
}

std::string best_text(const FrontEndFlow& flow) {
    const int o = flow.player().package().find_object(0x8b7e7e2b);
    return o < 0 ? "(no object)" : to_utf8(flow.player().state(size_t(o)).text);
}
}  // namespace

NFSU_TEST(records_rules) {
    RaceRecords r;
    check(r.empty() && !r.shown(1001, kForward), "no record at first");
    check(!r.add_time(1001, 2, kForward, 0), "no finished lap, no record");
    check(r.add_time(1001, 2, kForward, 80.0) && !r.add_time(1001, 2, kForward, 80.0) &&
              !r.add_time(1001, 2, kForward, 81.0) && r.add_time(1001, 2, kForward, 79.5),
          "only a faster lap is a new record");
    check(r.shown(1001, kForward)->value == 318000 && !r.shown(1001, kReverse) && !r.shown(1002, kForward),
          "ticks of 1/4000 s, separate per track and direction");
    check(r.add_time(1001, 4, kForward, 90.0) && r.shown(1001, kForward)->laps == 4,
          "the row with the most laps is shown, also when it is slower (0x4babe0)");
    check(r.add_points(1301, 2, kForward, 5000.4f) && !r.add_points(1301, 2, kForward, 5000) &&
              r.add_points(1301, 2, kForward, 6000) && r.shown(1301, kForward)->value == 6000,
          "drift: more points win");
    check(format_record_time(318000) == " 1:19.50" && format_record_time(4000 * 754 + 3999) == "12:34.99" &&
              format_record_time(4000 * 5) == " 0:05.00",
          "minutes, seconds, hundredths cut off");
}

NFSU_TEST(records_saved_per_profile) {
    const TempFolder dir("nfsu_test_records");
    {
        Career career = empty_career();
        Profiles profiles(dir.path());
        profiles.create("Max", career);
        career.records().add_time(1001, 2, kForward, 75.25);
        career.records().add_time(1001, 2, kReverse, 77);
        career.records().add_points(1301, 3, kForward, 12345);
        career.new_game("MIATA", 1, 100);
        check(shown_value(career, 1001) == 301000, "a new career keeps the records");
        check(profiles.save(career), "Max saved");
        profiles.create("Eva", career);
        check(career.records().empty(), "a new profile has no records");
    }
    Career career = empty_career();
    Profiles profiles(dir.path());
    check(profiles.select("Max", career), "Max loaded again");
    const auto drift = career.records().shown(1301, kForward);
    check(shown_value(career, 1001) == 301000 && shown_value(career, 1001, kReverse) == 308000 && drift &&
              drift->value == 12345 && drift->laps == 3,
          "all records are back");
    check(!career.records().add_time(1001, 2, kForward, 76) && career.records().add_time(1001, 2, kForward, 75),
          "a reloaded record still has to be beaten");
}

NFSU_TEST_DATA(records_in_track_selection) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career career = empty_career();
    flow.set_career(&career);
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);  // circuit
    flow.press(MenuKey::Accept);  // car
    const auto go_to = [&](int id, bool reverse) {
        for (int i = 0; i < 40; ++i) flow.press(MenuKey::Left);
        for (int i = 0; i < 40 && (flow.track_id() != id || flow.reverse() != reverse); ++i) flow.press(MenuKey::Right);
    };
    go_to(1001, kForward);
    check(flow.screen() == Screen::TrackSelect && flow.track_id() == 1001, "track selection on 1001");
    check(best_text(flow) == "Best Time:  1:11.60", "without a record the time of the track table: " + best_text(flow));
    career.records().add_time(1002, 2, kForward, 65.432);
    career.records().add_time(1002, 2, kReverse, 66.5);
    go_to(1002, kForward);
    check(best_text(flow) == "Best Time:  1:05.43", "record of 1002: " + best_text(flow));
    go_to(1002, kReverse);
    check(best_text(flow) == "Best Time:  1:06.50", "record of 1002 in reverse: " + best_text(flow));

    flow.press(MenuKey::Back);  // car
    flow.press(MenuKey::Back);  // mode
    for (int i = 0; i < 3; ++i) flow.press(MenuKey::Down);
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);
    go_to(1301, kForward);
    check(flow.mode() == RaceMode::Drift && flow.track_id() == 1301, "drift tracks");
    check(best_text(flow) == "POINTS: 100587 (4 Laps)", "drift points of the track table: " + best_text(flow));
    career.records().add_points(1302, 1, kForward, 777);
    go_to(1302, kForward);
    check(best_text(flow) == "POINTS: 777 (1 Lap)", "drift record: " + best_text(flow));

    // A locked track shows no time (0x4baeb9).
    Career locked(load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))));
    locked.new_game("MIATA", 1, 100);
    FrontEndFlow menu = FrontEndFlow::load(game_dir);
    menu.set_career(&locked);
    menu.press(MenuKey::Accept);
    menu.press(MenuKey::Accept);
    menu.press(MenuKey::Accept);
    for (int i = 0; i < 40; ++i) menu.press(MenuKey::Left);
    int open = 0, closed = 0, wrong = 0;
    for (size_t i = 0; i < menu.track_entries().size(); ++i) {
        const PackagePlayer& p = menu.player();
        const bool visible = p.state(size_t(p.package().find_object(0x8b7e7e2b))).visible;
        const bool unlocked = locked.track_unlocked(menu.track_id(), menu.reverse() ? 1 : 0);
        ++(unlocked ? open : closed);
        wrong += visible != unlocked;
        menu.press(MenuKey::Right);
    }
    check(open > 0 && closed > 0 && wrong == 0,
          "time only on open tracks (" + std::to_string(open) + " open, " + std::to_string(closed) + " locked)");
}

// A whole race of the engine: the sprint track counts the race time.
NFSU_TEST_DATA(records_after_a_race) {
    RaceSetup setup;
    setup.track_id = 1102;
    setup.laps = 2;  // open tracks always drive one lap
    setup.autodrive = true;
    RaceSimulation sim(game_dir, setup);
    RaceRecords records;
    check(!records.add_race(sim), "no record before the start");
    for (int i = 0; i < 60 * 300 && !sim.race().racer(0).finished; ++i) sim.update(RaceSimulation::kStep);
    const RacerStatus& me = sim.race().racer(0);
    check(me.finished && records.add_race(sim) && !records.add_race(sim), "finished race is a record, once");
    const auto r = records.shown(1102, kForward);
    check(r && r->laps == 1 && std::abs(double(r->value) / kTicksPerSecond - me.finish_time) < 0.001,
          "sprint: the race time is the record (" + (r ? format_record_time(r->value) : std::string("none")) + ")");
}
