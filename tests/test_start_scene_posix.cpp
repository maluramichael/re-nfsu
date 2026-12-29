// The start scene leaves the race alone: the real program drives the same race with it, without it and with it skipped.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "check.h"
#include "run_program_posix.h"

namespace nfsu::test {
namespace {

struct Run {
    bool ended = false, played = false;
    std::vector<std::string> states;  // hash of the race every five seconds
};

Run drive(const std::string& game_dir, const std::string& name, const std::vector<std::string>& options) {
    namespace fs = std::filesystem;
    // Own copy in an own folder: the program writes its log next to itself.
    const fs::path dir = fs::temp_directory_path() / ("nfsu_scene_" + name + "_" + std::to_string(getpid()));
    fs::create_directories(dir);
    fs::copy_file(NFSU_APP_EXE, dir / "nfsu", fs::copy_options::overwrite_existing);
    std::vector<std::string> args = {(dir / "nfsu").string(),
                                     "-data",
                                     game_dir,
                                     "-background",
                                     "-mute",
                                     "-mode",
                                     "race",
                                     "-track",
                                     "1102",
                                     "-autodrive",
                                     "-turbo",
                                     "-quit",
                                     "60",
                                     "-fixed-dt",
                                     "0.0166667"};
    args.insert(args.end(), options.begin(), options.end());
    Run run;
    run.ended = run_limited(args, std::chrono::seconds(90));
    std::ifstream log(dir / "nfsu.log");
    for (std::string line; std::getline(log, line);) {
        run.played = run.played || line.find("Race: start scene runs") != std::string::npos;
        const size_t at = line.find("Race: state ");
        if (at != std::string::npos) run.states.push_back(line.substr(at));
    }
    log.close();
    fs::remove_all(dir);
    return run;
}

}  // namespace

NFSU_TEST_DATA(start_scene_same_race_in_the_program) {
    const Run without = drive(game_dir, "off", {"-start-scene", "off"});
    Run with = drive(game_dir, "on", {"-start-scene", "on"});
    Run skipped = drive(game_dir, "skip", {"-start-scene", "on", "-keys", "accept"});
    check(without.ended && !without.played, "a race without the scene");
    // The runs last equally long, so those with the scene see less of the race.
    constexpr size_t kCompared = 8;
    check(without.states.size() > kCompared, std::to_string(without.states.size()) + " states of the race");
    for (Run* run : {&with, &skipped}) {
        const std::string name = run == &with ? "whole scene" : "skipped scene";
        check(run->ended && run->played && run->states.size() >= kCompared, name + ": scene and race ran");
        run->states.resize(kCompared);
        check(std::equal(run->states.begin(), run->states.end(), without.states.begin()),
              name + ": the race is the same bit for bit, last " + run->states.back());
    }
}

}  // namespace nfsu::test
