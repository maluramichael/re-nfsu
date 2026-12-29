// The start scene leaves the race alone: the real program drives the same race with it, without it and with it skipped.
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "check.h"
#include "hidden_game.h"

namespace nfsu::test {
namespace {

constexpr const char* kSceneRuns = "Race: start scene runs";
constexpr const char* kRaceState = "Race: state ";  // hash of the race every five seconds
constexpr size_t kCompared = 8;

std::vector<std::string> arguments(const std::string& game_dir, const std::vector<std::string>& options) {
    std::vector<std::string> args = {"-data",      game_dir,   "-background", "-mute",
                                     "-mode",      "race",     "-track",      "1102",
                                     "-autodrive", "-turbo",   "-quit",       std::to_string(kLongestWait.count()),
                                     "-fixed-dt",  "0.0166667"};
    args.insert(args.end(), options.begin(), options.end());
    return args;
}

std::vector<std::string> compared_states(const HiddenGame& game) {
    std::vector<std::string> states = game.all_logged(kRaceState);
    states.resize(std::min(states.size(), kCompared));
    return states;
}

}  // namespace

NFSU_TEST_DATA(start_scene_same_race_in_the_program) {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("nfsu_scene_" + std::to_string(getpid()));
    const HiddenGame without(folder / "off", arguments(game_dir, {"-start-scene", "off"}));
    const HiddenGame with(folder / "on", arguments(game_dir, {"-start-scene", "on"}));
    const HiddenGame skipped(folder / "skip", arguments(game_dir, {"-start-scene", "on", "-keys", "accept"}));
    const bool logged = wait_for_logs({&without, &with, &skipped}, kRaceState, {}, kCompared);
    check(logged, "all three races log " + std::to_string(kCompared) + " states");
    if (!logged) return;
    check(without.logged(kSceneRuns).empty(), "a race without the scene");
    const std::vector<std::string> expected = compared_states(without);
    for (const HiddenGame* game : {&with, &skipped}) {
        check(!game->logged(kSceneRuns).empty(), game->name() + ": the scene ran");
        check(compared_states(*game) == expected,
              game->name() + ": the race is the same bit for bit, last " + expected.back());
    }
}

}  // namespace nfsu::test
