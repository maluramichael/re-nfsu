// Quick race from the menu: track selection with both directions, options screen, several tracks in a row, the race
// that comes out of it (docs/frontend/quick-race.md).
#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "game/career_race.h"
#include "game/quick_race.h"
#include "game/race_simulation.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

using Row = QuickRaceRow;
constexpr bool kForward = false, kReverse = true;
constexpr bool kFinished = true;

bool visible(const FrontEndFlow& flow, const std::string& name) {
    const int o = find_named(flow.player(), name);
    return o >= 0 && flow.player().state(size_t(o)).visible;
}

std::string shown_text(const FrontEndFlow& flow, const std::string& name) {
    const int o = find_named(flow.player(), name);
    if (o < 0) return "(missing)";
    const ObjectState& s = flow.player().state(size_t(o));
    if (s.has_text) return to_utf8(s.text);
    const std::u16string* label = flow.language().find(s.label_hash);
    return label ? to_utf8(*label) : "(none)";
}

void press(FrontEndFlow& flow, MenuKey key, int times = 1) {
    for (int i = 0; i < times; ++i) flow.press(key);
}

// From the main menu to the track selection of the mode in this place of the list.
void open_mode(FrontEndFlow& flow, int place) {
    press(flow, MenuKey::Accept);
    press(flow, MenuKey::Down, place);
    press(flow, MenuKey::Accept, 2);  // mode, car
}

bool go_to(FrontEndFlow& flow, int track, bool reverse) {
    press(flow, MenuKey::Left, 40);
    for (int i = 0; i < 40 && (flow.track_id() != track || flow.reverse() != reverse); ++i) flow.press(MenuKey::Right);
    return flow.track_id() == track && flow.reverse() == reverse;
}

Career empty_career() {
    return Career(std::vector<CareerEvent>{});
}

// Laps 4, catch-up off, traffic heavy, skill hard.
void change_options(FrontEndFlow& flow) {
    const auto bar = [&](const char* name) {
        return flow.player().state(size_t(find_named(flow.player(), name))).data.i(data_offset::Color + 3);
    };
    check(bar("highlightback1") > 0 && bar("highlightback2") == 0, "the first row is marked");
    press(flow, MenuKey::Right, 2);
    check(shown_text(flow, "Option1Data") == "4", "laps: " + shown_text(flow, "Option1Data"));
    flow.press(MenuKey::Down);
    check(bar("highlightback1") == 0 && bar("highlightback2") > 0, "then the second");
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Down);
    press(flow, MenuKey::Right, 2);
    flow.press(MenuKey::Down);
    flow.press(MenuKey::Right);
    check(shown_text(flow, "Option2Data") != "(none)" && shown_text(flow, "Option3Data") != "(none)",
          "values: " + shown_text(flow, "Option2Data") + ", " + shown_text(flow, "Option3Data") + ", " +
              shown_text(flow, "Option4Data"));
}

// The race of the request on the track: direction, laps, traffic, and hard opponents are better than easy ones.
void check_race(const std::string& game_dir, const RaceRequest& request) {
    RaceSetup setup;
    setup.track_id = request.track_id;
    setup.reverse = request.reverse;
    setup.opponent_cars = {"CIVIC", "GOLF", "RX7"};
    const bool own_laps = true;
    apply_quick_race_options(request.options, own_laps, setup);
    const RaceSimulation sim(game_dir, setup);
    check(sim.race().config().reverse && sim.race().lap_target() == 4 && sim.traffic() && sim.traffic()->size() > 0,
          "the race runs in reverse over 4 laps with traffic");
    int low = 9;
    for (size_t k = 1; k < sim.racer_count(); ++k) low = std::min(low, sim.racer(k).skill);
    setup.difficulty = 0;
    const RaceSimulation easy(game_dir, setup);
    int high = 0;
    for (size_t k = 1; k < easy.racer_count(); ++k) high = std::max(high, easy.racer(k).skill);
    check(low > high,
          "hard opponents are better than easy ones (" + std::to_string(low) + " > " + std::to_string(high) + ")");
}

}  // namespace

NFSU_TEST(quick_race_option_rows) {
    QuickRaceSettings s;
    const QuickRaceOptions& circuit = s.of(QuickRaceMode::Circuit);
    check(circuit.laps == 2 && circuit.skill == 1 && circuit.traffic == 1 && circuit.catch_up && circuit.track == -1,
          "circuit defaults");
    check(s.of(QuickRaceMode::Drift).traffic == 0 && !s.of(QuickRaceMode::Drift).catch_up &&
              !s.of(QuickRaceMode::Drag).catch_up && s.of(QuickRaceMode::LapKnockout).laps == 3,
          "defaults of drift, drag and knockout");
    bool open = true;
    for (int m = 0; m < kQuickRaceModes; ++m) open = open && s.of(QuickRaceMode(m)).unlocked;
    check(open, "a new profile has every mode");
    check(quick_race_rows(QuickRaceMode::Circuit) ==
                  std::vector<Row>{Row::Laps, Row::CatchUp, Row::Traffic, Row::Skill} &&
              quick_race_rows(QuickRaceMode::Sprint) == std::vector<Row>{Row::CatchUp, Row::Traffic, Row::Skill} &&
              quick_race_rows(QuickRaceMode::Drag) == std::vector<Row>{Row::Traffic, Row::Skill} &&
              quick_race_rows(QuickRaceMode::Drift) == std::vector<Row>{Row::Laps, Row::Skill} &&
              quick_race_rows(QuickRaceMode::FreeRun) == std::vector<Row>{Row::Traffic},
          "rows per mode");
    QuickRaceOptions o;
    o.laps = 10;
    step_quick_race_row(o, Row::Laps, 1);
    check(o.laps == 1, "laps wrap from 10 to 1");
    step_quick_race_row(o, Row::Laps, -1);
    check(o.laps == 10, "and back");
    o.races = 8;
    step_quick_race_row(o, Row::Races, 1);
    o.traffic = 0;
    step_quick_race_row(o, Row::Traffic, -1);
    o.skill = 2;
    step_quick_race_row(o, Row::Skill, 1);
    check(o.races == 3 && o.traffic == 3 && o.skill == 0, "races 3 to 8, traffic 0 to 3, skill 0 to 2");
}

NFSU_TEST(quick_race_options_saved_per_profile) {
    Career career = empty_career();
    check(career.save().find("quickrace") == std::string::npos, "unchanged options add no line");
    QuickRaceOptions& o = career.quick_race().of(QuickRaceMode::Circuit);
    o.track = 1005;
    o.reverse = true;
    o.laps = 5;
    o.skill = 2;
    o.traffic = 3;
    o.catch_up = false;
    career.quick_race().of(QuickRaceMode::Drag).unlocked = false;
    career.new_game("MIATA", 1, 100);
    const std::string text = career.save();
    Career again = empty_career();
    check(again.load(text), "loaded again");
    check(again.quick_race().of(QuickRaceMode::Circuit) == o && !again.quick_race().of(QuickRaceMode::Drag).unlocked,
          "options and mode lock are back, a new career keeps them");
    for (const char* bad : {"0 1005 0 11 1 1 3 1 1", "7 1005 0 2 1 1 3 1 1", "0 1005 0 2 3 1 3 1 1", "0 1005"}) {
        QuickRaceSettings s;
        std::istringstream in(bad);
        check(!s.read(in), std::string("refused: ") + bad);
    }
}

// A reverse race with other laps, opponents and traffic, from the main menu into the race.
NFSU_TEST_DATA(quick_race_reverse_with_options) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career career = empty_career();
    flow.set_career(&career);
    open_mode(flow, 0);
    check(flow.screen() == Screen::TrackSelect && !visible(flow, "Track_Reverse"), "track selection, forward first");
    check(go_to(flow, 1003, kReverse) && visible(flow, "Track_Reverse"), "1003 in reverse with its mark");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::RaceOptions, "options screen");
    check(shown_text(flow, "Option1Data") == "2" && visible(flow, "Option4Data") && !visible(flow, "Option5Data"),
          "four rows, 2 laps");
    change_options(flow);
    flow.press(MenuKey::Accept);
    const auto r = flow.take_race_request();
    check(r.has_value(), "the race starts");
    if (!r) return;
    check(r->track_id == 1003 && r->reverse && r->options.laps == 4 && r->options.traffic == 3 &&
              r->options.skill == 2 && !r->options.catch_up && r->series.empty(),
          "track, direction and options in the request");
    check(flow.take_save_request(), "the choice is saved");

    // The same profile finds its track and options again.
    FrontEndFlow second = FrontEndFlow::load(game_dir);
    Career loaded = empty_career();
    check(loaded.load(career.save()), "profile loaded");
    second.set_career(&loaded);
    open_mode(second, 0);
    check(second.track_id() == 1003 && second.reverse(), "the track of the profile is chosen");
    second.press(MenuKey::Accept);
    check(shown_text(second, "Option1Data") == "4", "and its laps");
    check_race(game_dir, *r);
}

// The races of a series share opponents and points, the last standings are the sum of all.
NFSU_TEST(quick_race_series_points) {
    CareerRun run = quick_race_series({{1003, true, 3}, {1102, false, 2}, {1005, false, 1}}, 2, {0, "Max", "MIATA", 0},
                                      {"GOLF", "RX7"});
    check(run.is_tournament() && run.stage_count() == 3 && run.entrants().size() == 3, "a tournament of three");
    const RaceSetup first = career_race_setup(run, {});
    check(first.track_id == 1003 && first.reverse && first.laps == 3 && first.opponent_cars.size() == 2 &&
              first.difficulty == 2 && first.player_car == "MIATA",
          "first race");
    run.record_stage({{100, 1, kFinished, 60}, {0, 2, kFinished, 61}, {101, 3, kFinished, 62}});
    check(run.advance() && run.stage().track == 1102 && career_race_setup(run, {}).track_id == 1102, "second race");
    run.record_stage({{0, 1, kFinished, 60}, {101, 2, kFinished, 61}, {100, 3, kFinished, 62}});
    check(run.total_points(0) == 14 && run.total_points(100) == 12 && run.standings().front() == 0, "points add up");
}

NFSU_TEST_DATA(quick_race_track_screen) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    open_mode(flow, 0);
    std::string order;
    for (const TrackEntry& t : flow.track_entries()) order += std::to_string(t.id) + (t.reverse ? "r " : " ");
    check(order == "1003 1005 1006 1002 1008 1001 1004 1007 1003r 1005r 1006r 1002r 1008r 1001r 1004r 1007r ",
          "order of the circuits: " + order);
    check(!visible(flow, "TrackLength") && !visible(flow, "MultiTrackSelect_Group"), "a circuit shows no length");
    const PackagePlayer* map = flow.background();
    const int image = map ? find_named(*map, "TrackImage") : -1;
    check(image >= 0 && map->state(size_t(image)).visible &&
              map->state(size_t(image)).texture_hash == feng_hash("TRACK_1003"),
          "map of the track");
    press(flow, MenuKey::Back, 2);
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept, 2);
    check(flow.mode() == RaceMode::Sprint && go_to(flow, 1102, kForward) && visible(flow, "TrackLength"),
          "sprint 1102");
    const std::string km = shown_text(flow, "TrackLength");
    check(km.find("4.3") != std::string::npos, "length in km: " + km);
    press(flow, MenuKey::Back, 2);
    press(flow, MenuKey::Down, 2);
    press(flow, MenuKey::Accept, 2);
    bool reverse = false;
    for (const TrackEntry& t : flow.track_entries()) reverse = reverse || t.reverse;
    check(flow.mode() == RaceMode::Drift && !reverse, "drift has no reverse tracks");
}

NFSU_TEST_DATA(quick_race_locked_mode) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career career = empty_career();
    career.quick_race().of(QuickRaceMode::Circuit).unlocked = false;
    flow.set_career(&career);
    open_mode(flow, 0);
    check(flow.mode() == RaceMode::Sprint, "a locked mode is not in the list, sprint comes first");
}

NFSU_TEST_DATA(quick_race_several_tracks) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.press(MenuKey::Accept);
    press(flow, MenuKey::Up);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::ModeSelect, "without multi_track the seventh button is split screen, no series");
    flow.press(MenuKey::Back);
    flow.press(MenuKey::Back);
    Settings settings;
    settings.multi_track = true;
    flow.set_settings(&settings);
    flow.press(MenuKey::Accept);
    check(visible(flow, "Mode_7"), "seventh mode with multi_track");
    press(flow, MenuKey::Up);
    press(flow, MenuKey::Accept, 2);  // mode, car
    check(flow.mode() == RaceMode::SeveralTracks && flow.screen() == Screen::RaceOptions, "options first");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::TrackSelect && visible(flow, "MultiTrackSelect_Group") &&
              shown_text(flow, "MultiTrack_3") == "<empty>" && shown_text(flow, "MultiTrack_4").empty(),
          "three free places");
    check(go_to(flow, 1003, kReverse), "1003 in reverse");
    flow.press(MenuKey::Accept);
    check(go_to(flow, 1102, kForward), "a sprint too");
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);
    check(flow.series().size() == 3 && flow.asking(), "full: the question");
    flow.press(MenuKey::Back);
    flow.press(MenuKey::Back);
    check(flow.series().size() == 2 && flow.screen() == Screen::TrackSelect, "Back takes the last one away");
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    const auto r = flow.take_race_request();
    check(r && r->series.size() == 3 && r->track_id == 1003 && r->reverse && r->series[1].track == 1102 &&
              r->series[1].laps == 2,
          "the series starts with its first track");
}

// Key C / Race Options in the mode list opens MU_QuickRaceOptions_PC.fng directly; accepting goes on to the car
// selection (message 0x9089192b in Screen_MU_QuickRaceModeSelect), Back returns to the mode list.
NFSU_TEST_DATA(quick_race_direct_options) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::ModeSelect, "mode list");
    flow.press(MenuKey::Customize);
    check(flow.screen() == Screen::RaceOptions && flow.mode() == RaceMode::Circuit,
          "key C opens the race options of the focused mode directly");
    flow.press(MenuKey::Right);  // laps 2 -> 3 (circuit)
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::CarSelect && !flow.take_race_request() && flow.mode() == RaceMode::Circuit,
          "accepting the direct options goes to the car selection, not into the race");
    check(flow.quick_race().of(QuickRaceMode::Circuit).laps == 3, "the changed option is kept");
    check(flow.take_save_request(), "the changed direct option is saved");

    FrontEndFlow back = FrontEndFlow::load(game_dir);
    back.press(MenuKey::Accept);
    back.press(MenuKey::Customize);
    check(back.screen() == Screen::RaceOptions, "direct options open");
    back.press(MenuKey::Right);
    back.press(MenuKey::Back);
    check(back.screen() == Screen::ModeSelect, "Back returns to the mode list");
    check(back.take_save_request(), "the changed option is saved when leaving the direct options");
}
