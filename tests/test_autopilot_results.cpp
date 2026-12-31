// The autopilot in the menu after a race of the career.
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "autopilot/autopilot.h"
#include "check.h"
#include "core/file.h"
#include "core/language.h"
#include "frontend/race_results.h"
#include "game/career_run.h"
#include "hud/hud.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

CareerRun tournament() {
    CareerEvent e;
    e.id = 6;
    e.kind = 1;
    e.stages = {{1003, 2, 0}, {1004, 2, 0}};
    return CareerRun(e, 1, {{0, "Player", "MIATA"}, {100, "a", "CIVIC"}, {101, "b", "GOLF"}, {102, "c", "NEON"}});
}

// The keys of the autopilot from the first page to the end of the menu. Nothing: he does not get out.
std::optional<ResultsExit> autopilot_answers(const RaceSimulation& sim, const ResultsFlow::ShowScreen& show,
                                             CareerRun& run, const LanguageTable& language,
                                             autopilot::Autopilot& pilot) {
    ResultsFlow flow(show, sim, &run, {language});
    autopilot::Scene scene;
    scene.race = &sim;
    scene.results = &flow;
    scene.run = &run;
    for (int i = 0; i < 40; ++i) {
        const autopilot::Input in = pilot.update(scene, 0.6f);
        ResultsKeys keys;
        keys.up = in.key == MenuKey::Up;
        keys.down = in.key == MenuKey::Down;
        keys.accept = in.key == MenuKey::Accept;
        if (const std::optional<ResultsExit> exit = flow.update(keys, 0.6f)) {
            // The menu stays in the picture for a moment, he must not decide again.
            for (int k = 0; k < 4; ++k) check(!pilot.update(scene, 0.6f).key, "one decision per race");
            return exit;
        }
    }
    return std::nullopt;
}

}  // namespace

// Without the over-car he lost a tournament for the first time and went up and down in the menu for an hour of game
// time, the first button is at the bottom (NFS-6534).
NFSU_TEST_DATA(autopilot_drives_lost_tournament_race_again) {
    const LanguageTable language = LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    const RaceSimulation sim(game_dir, setup);
    const std::vector<FengPackage> packages = hud::load_ingame_packages(game_dir);
    std::unique_ptr<PackagePlayer> page;
    const ResultsFlow::ShowScreen show = [&](const std::string& name) {
        const FengPackage* p = find_package(packages, name);
        page = p ? std::make_unique<PackagePlayer>(*p) : nullptr;
        return page.get();
    };
    CareerRun run = tournament();
    autopilot::Autopilot pilot{autopilot::Settings{}};
    const std::vector<StageRow> player_first = {
        {0, 1, true, 90.0}, {100, 2, true, 91.0}, {101, 3, true, 92.0}, {102, 4, true, 93.0}};
    const std::vector<StageRow> player_last = {
        {100, 1, true, 90.0}, {101, 2, true, 91.0}, {102, 3, true, 92.0}, {0, 4, true, 93.0}};
    const auto answer = [&] {
        const std::optional<ResultsExit> exit = autopilot_answers(sim, show, run, language, pilot);
        pilot.mode_changed();
        return exit;
    };
    run.record_stage(player_last);
    check(answer() == ResultsExit::RunStage && run.stage_index() == 0, "a lost race is driven again");
    run.record_stage(player_first);
    check(answer() == ResultsExit::RunStage && run.stage_index() == 1, "after a win comes the next race");
    run.record_stage(player_last);
    check(answer() == ResultsExit::RunStage && run.stage_index() == 1, "the last race too is driven again");
    run.record_stage(player_first);
    check(answer() == ResultsExit::LeaveEvent && run.player_won(), "then the tournament is won");
    check(pilot.tally().repeated == 2 && !pilot.failed(), "two repeats");

    // A car just above the limit of its class: after two lost races he leaves to take parts off.
    setup.player_car = "GOLF";
    setup.upgrades = UpgradeSpec::all(2);
    const RaceSimulation strong(game_dir, setup);
    CareerRun again = tournament();
    autopilot::Autopilot second{autopilot::Settings{}};
    std::vector<std::optional<ResultsExit>> exits;
    for (int i = 0; i < 2; ++i) {
        again.record_stage(player_last);
        exits.push_back(autopilot_answers(strong, show, again, language, second));
        second.mode_changed();
    }
    check(exits[0] == ResultsExit::RunStage && exits[1] == ResultsExit::LeaveEvent && !second.failed(),
          "to the garage after the second lost race");
}
