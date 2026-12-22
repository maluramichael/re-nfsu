// Movie sound in the real game flow: starts the real program hidden with the intro on and reads from its log how much
// sound reached the mixer. The decoder tests (test_movie.cpp) stay green when the game never starts the sound.
// macOS only: hidden runs mix there without an output device, DirectSound on Windows would be audible.
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "check.h"

extern char** environ;

namespace nfsu::test {
namespace {

// Runs the program and ends it after the limit. true: it ended by itself with exit code 0.
bool run_limited(std::vector<std::string> args, std::chrono::seconds limit) {
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], nullptr, nullptr, argv.data(), environ) != 0) return false;
    const auto end = std::chrono::steady_clock::now() + limit;
    int status = 0;
    while (waitpid(pid, &status, WNOHANG) == 0) {
        if (std::chrono::steady_clock::now() > end) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

}  // namespace

NFSU_TEST_DATA(movie_sound_in_real_game_flow) {
    namespace fs = std::filesystem;
    // Own copy in an own folder: the program writes its log next to itself, and other runs must not mix in.
    const fs::path dir = fs::temp_directory_path() / ("nfsu_movie_flow_" + std::to_string(getpid()));
    fs::create_directories(dir);
    fs::copy_file(NFSU_APP_EXE, dir / "nfsu", fs::copy_options::overwrite_existing);

    // The normal start with the intro. -showcase-sound keeps the mixer running in a hidden run.
    const bool ended = run_limited(
        {(dir / "nfsu").string(), "-data", game_dir, "-background", "-intro", "-showcase-sound", "-quit", "8"},
        std::chrono::seconds(60));
    check(ended, "the program plays the intro and ends by itself");

    std::ifstream log(dir / "nfsu.log");
    double given = 0, mixed = 0, peak = 0;
    bool found = false;
    for (std::string line; !found && std::getline(log, line);)
        found = std::sscanf(line.c_str(), "Film: sound %lf s given, %lf s mixed, peak %lf", &given, &mixed, &peak) == 3;
    log.close();
    fs::remove_all(dir);
    std::printf("     first intro movie: %.1f s given, %.1f s mixed, peak %.3f\n", given, mixed, peak);
    check(found, "the first intro movie starts its sound");
    check(given > 1 && mixed > given - 0.5, "the whole sound of the movie goes through the mixer");
    check(peak > 0.05, "and it is audible at the default volumes");
}

}  // namespace nfsu::test
