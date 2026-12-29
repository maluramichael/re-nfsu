// Two whole programs in a race that one of them loads for longer than the connection may be silent (net/link.h).
#include <signal.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "check.h"
#include "free_port.h"
#include "hidden_game.h"
#include "net/link.h"

namespace nfsu::test {
namespace {

using Clock = std::chrono::steady_clock;

constexpr const char* kSlowLoad = "NFSU_TEST_LOAD_SECONDS";  // app/main.cpp
constexpr const char* kLoadSeconds = "25";                   // more than net::LinkTiming::timeout
constexpr const char* kRaceRuns = "Race: state";
constexpr const char* kAlone = "Net race: 1 player";

std::vector<std::string> arguments(const std::string& game_dir, const std::string& name) {
    return {"-data",     game_dir,  "-background", "-mute",
            "-res",      "640x480", "-quit",       std::to_string(kLongestWait.count()),
            "-net-name", name,      "-autodrive"};
}

std::vector<std::string> with(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

double seconds_since(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

}  // namespace

NFSU_TEST_DATA(online_slow_load_keeps_player) {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("nfsu_slow_load_" + std::to_string(getpid()));
    const std::string port = std::to_string(free_port());
    const HiddenGame host(folder / "host", with(arguments(game_dir, "Boss"),
                                                {"-net-host", "2", "-net-port", port, "-track", "1001", "-laps", "9"}));
    check(wait_for_logs({&host}, "Net race: host"), "the host has opened its game");
    setenv(kSlowLoad, kLoadSeconds, 1);
    const HiddenGame player(folder / "player", with(arguments(game_dir, "Guest"), {"-net-join", "127.0.0.1:" + port}));
    unsetenv(kSlowLoad);
    // Written every five seconds of a race that runs. Without the player the host starts alone.
    check(wait_for_logs({&host}, kRaceRuns), "the race starts");
    const bool kept = host.all_logged(kAlone).size() == 1;  // when it opened its game
    check(kept, "the host has kept the player during the load");
    if (!kept) return;
    check(wait_for_logs({&player}, kRaceRuns), "and the player is in the race");

    check(kill(player.pid(), SIGSTOP) == 0, "the player freezes");
    const Clock::time_point frozen = Clock::now();
    check(wait_for_logs({&host}, kAlone, {}, 2), "the host notices that the player is gone");
    const double noticed = seconds_since(frozen);
    std::printf("     noticed after %.1f s\n", noticed);
    const double timeout = net::LinkTiming().timeout;
    check(noticed > timeout - 2 && noticed < timeout + 5, "after 20 seconds");
}

}  // namespace nfsu::test
