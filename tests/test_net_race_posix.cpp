// The whole program twice: a host and a player race against each other hidden, over real sockets and in real time, with
// 100 ms delay and 2 % loss in both directions. Both have to log the same result.
#include <signal.h>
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

namespace nfsu::test {
namespace {

namespace fs = std::filesystem;

// The program in a folder of its own, because it writes its log next to itself. Ends it in the destructor.
class HiddenGame {
public:
    HiddenGame(fs::path folder, std::vector<std::string> args) : folder_(std::move(folder)) {
        fs::create_directories(folder_);
        fs::copy_file(NFSU_APP_EXE, folder_ / "nfsu", fs::copy_options::overwrite_existing);
        args.insert(args.begin(), (folder_ / "nfsu").string());
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (std::string& a : args) argv.push_back(a.data());
        argv.push_back(nullptr);
        start(argv);
    }
    HiddenGame(const HiddenGame&) = delete;
    HiddenGame& operator=(const HiddenGame&) = delete;
    HiddenGame(HiddenGame&&) = delete;
    HiddenGame& operator=(HiddenGame&&) = delete;
    ~HiddenGame() {
        if (pid_ > 0) {
            kill(pid_, SIGKILL);
            waitpid(pid_, nullptr, 0);
        }
        std::error_code ignored;
        fs::remove_all(folder_, ignored);
    }

    // What follows the text in the first line of the log that has it.
    std::string logged(const std::string& text) const {
        std::ifstream log(folder_ / "nfsu.log");
        for (std::string line; std::getline(log, line);)
            if (const size_t at = line.find(text); at != std::string::npos) return line.substr(at + text.size());
        return {};
    }

private:
    void start(const std::vector<char*>& argv) {
        pid_ = fork();
        if (pid_ != 0) return;
        execv(argv[0], argv.data());
        _exit(127);
    }

    fs::path folder_;
    pid_t pid_ = -1;
};

}  // namespace

NFSU_TEST_DATA(net_race_two_programs) {
    const fs::path folder = fs::temp_directory_path() / ("nfsu_net_race_" + std::to_string(getpid()));
    const std::string port = std::to_string(20000 + getpid() % 20000);
    const std::vector<std::string> common = {"-data", game_dir,    "-background", "-mute", "-autodrive", "-quit",
                                             "150",   "-net-line", "100,2",       "-res",  "640x480"};
    std::vector<std::string> host = common, player = common;
    host.insert(host.end(), {"-net-host", "2", "-net-port", port, "-net-name", "Boss", "-event", "drag", "-track",
                             "1201", "-car", "RX7", "-tune", "1"});
    player.insert(player.end(), {"-net-join", "127.0.0.1:" + port, "-net-name", "Guest", "-car", "CIVIC"});
    std::string first, second;
    {
        const HiddenGame a(folder / "host", host);
        const HiddenGame b(folder / "player", player);
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(140);
        while ((first.empty() || second.empty()) && std::chrono::steady_clock::now() < end) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            first = a.logged("Net race: result: ");
            second = b.logged("Net race: result: ");
        }
    }
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    std::printf("     host:   %s\n     player: %s\n", first.c_str(), second.c_str());
    check(!first.empty() && first == second, "both programs show the same result");
    check(first.find("Boss finished") != std::string::npos && first.find("Guest finished") != std::string::npos,
          "and both cars have reached the finish");
}

}  // namespace nfsu::test
