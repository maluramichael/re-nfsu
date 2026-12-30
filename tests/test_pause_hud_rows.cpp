// The rows of HUD in the pause menu by the kind of race (Speed.exe 1.4, 0x4c2000).
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "core/language.h"
#include "fpu24.h"
#include "frontend/feng_hash.h"
#include "frontend/pause_menu.h"
#include "game/race_simulation.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

void press(PauseMenu& menu, MenuKey key, int times = 1) {
    for (int i = 0; i < times; ++i) {
        menu.press(key);
        menu.update(100);
    }
}

// Options, HUD (the last entry of the selection).
void open_hud(PauseMenu& menu) {
    menu.open();
    press(menu, MenuKey::Down, 2);
    press(menu, MenuKey::Accept);
    press(menu, MenuKey::Up);
    press(menu, MenuKey::Accept);
}

int object(const PackagePlayer& p, const std::string& name) {
    return p.package().find_object(feng_hash(name));
}

// The labels that can be seen: "Split Time, Position".
std::string shown_rows(const PackagePlayer& player) {
    std::string out;
    for (int i = 1; i <= 10; ++i) {
        const int name = object(player, "OptionName_" + std::to_string(i));
        if (name < 0 || !player.state(size_t(name)).visible) continue;
        const int text = object(player, "OptionNametext_" + std::to_string(i));
        std::string label = text < 0 ? "?" : to_utf8(player.state(size_t(text)).text);
        while (!label.empty() && (label.back() == ':' || label.back() == ' ')) label.pop_back();
        out += (out.empty() ? "" : ", ") + label;
    }
    return out;
}

struct Expected {
    const char* what = "";
    PausedRace race;
    const char* rows = "";
};

PausedRace race_of(const std::string& game_dir, const RaceSetup& setup) {
    return paused_race(RaceSimulation(game_dir, setup));
}

}  // namespace

NFSU_TEST_DATA(pause_hud_rows) {
    const LanguageTable language = LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    const std::vector<FengPackage> packages = PauseMenu::load_packages(game_dir);
    constexpr bool kFreeRun = true, kLimit = true, kTwoPlayers = false;
    const Expected all[] = {
        {"circuit, knockout", {StyleMode::Circuit}, "Split Time, Position, Leader Board, Lap Info, Score"},
        {"sprint", {StyleMode::Sprint}, "Split Time, Position, Leader Board, Score"},
        {"time trial", {StyleMode::Sprint, !kFreeRun, kLimit}, "Split Time, Position, Leader Board, Score"},
        {"limit on a circuit", {StyleMode::Circuit, !kFreeRun, kLimit}, "Split Time, Position, Score"},
        {"drag", {StyleMode::Drag}, "Split Time, Position, Score"},
        {"drift", {StyleMode::Drift}, "Split Time, Position, Leader Board, Lap Info, Score"},
        {"free run", {StyleMode::Circuit, kFreeRun}, "Split Time, Lap Info"},
        {"free run, sprint track", {StyleMode::Sprint, kFreeRun}, "Split Time"},
        {"circuit, two players",
         {StyleMode::Circuit, !kFreeRun, !kLimit, kTwoPlayers},
         "Split Time, Position, Leader Board, Lap Info"},
        {"sprint, two players",
         {StyleMode::Sprint, !kFreeRun, !kLimit, kTwoPlayers},
         "Split Time, Position, Leader Board"},
        {"drag, two players", {StyleMode::Drag, !kFreeRun, !kLimit, kTwoPlayers}, "Split Time, Position"},
    };
    for (const Expected& e : all) {
        Settings settings;
        PauseMenu menu(packages, language, settings, e.race);
        open_hud(menu);
        const std::string rows = shown_rows(menu.player());
        check(rows == e.rows, std::string(e.what) + ": " + rows);
    }

    // Free run: the second row is Lap Info, the hidden ones keep their values.
    Settings settings;
    settings.options.hud_position = false;
    PauseMenu menu(packages, language, settings, {StyleMode::Circuit, kFreeRun});
    open_hud(menu);
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Right);
    const GameOptions& o = settings.options;
    check(!o.hud_lap_info && !o.hud_position && o.hud_leader_board && o.hud_score, "only Lap Info changes");
}

NFSU_TEST_DATA(pause_race_kinds) {
    const Fpu24 fpu;
    RaceSetup circuit;
    circuit.track_id = 1001;
    PausedRace race = race_of(game_dir, circuit);
    check(race.mode == StyleMode::Circuit && !race.free_run && !race.time_limit && race.one_player, "circuit");

    RaceSetup free_run = circuit;
    free_run.free_run = true;
    race = race_of(game_dir, free_run);
    check(race.mode == StyleMode::Circuit && race.free_run && !race.time_limit, "free run");

    RaceSetup online = circuit;
    online.remotes.push_back({"Other", "RX7", {}, 1});
    check(race_of(game_dir, online).time_limit, "a race between games has a time limit (0x4b6501)");

    RaceSetup split = circuit;
    split.second_car = "RX7";
    check(!race_of(game_dir, split).one_player, "split screen");

    RaceSetup trial;
    trial.track_id = 1102;
    trial.time_trial = true;
    trial.time_limit = 105;
    race = race_of(game_dir, trial);
    check(race.mode == StyleMode::Sprint && race.time_limit, "time trial");

    RaceSetup drag;
    drag.track_id = 1201;
    drag.mode = DriveMode::Drag;
    check(race_of(game_dir, drag).mode == StyleMode::Drag, "drag");

    RaceSetup drift;
    drift.track_id = 1301;
    drift.mode = DriveMode::Drift;
    check(race_of(game_dir, drift).mode == StyleMode::Drift, "drift");
}
