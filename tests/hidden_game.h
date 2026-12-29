#pragma once
// The whole program, hidden, for tests that wait for lines of its log. Not on Windows.
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "wait_limits.h"

namespace nfsu::test {

// The program in a folder of its own, because it writes its log next to itself. Ends it in the destructor.
class HiddenGame {
public:
    HiddenGame(std::filesystem::path folder, std::vector<std::string> args) : folder_(std::move(folder)) {
        std::filesystem::create_directories(folder_);
        std::filesystem::copy_file(NFSU_APP_EXE, folder_ / "nfsu", std::filesystem::copy_options::overwrite_existing);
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
        std::filesystem::remove_all(folder_, ignored);
    }

    // Closes the game as its window would (SDL turns SIGTERM into a quit), so it can say goodbye. false: it goes on.
    bool quit() {
        if (pid_ <= 0) return false;
        kill(pid_, SIGTERM);
        for (const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20);
             std::chrono::steady_clock::now() < end;) {
            if (waitpid(pid_, nullptr, WNOHANG) == pid_) {
                pid_ = -1;
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return false;
    }

    pid_t pid() const { return pid_; }
    bool running() const {
        siginfo_t ended = {};
        // WNOWAIT leaves the exit status for the destructor.
        return pid_ > 0 && waitid(P_PID, id_t(pid_), &ended, WEXITED | WNOHANG | WNOWAIT) == 0 && ended.si_pid == 0;
    }

    // What follows the text in every line of the log that has it, in order.
    std::vector<std::string> all_logged(const std::string& text) const {
        std::vector<std::string> found;
        std::ifstream log(folder_ / "nfsu.log");
        for (std::string line; std::getline(log, line);)
            if (const size_t at = line.find(text); at != std::string::npos)
                found.push_back(line.substr(at + text.size()));
        return found;
    }
    // The same for the first of these lines.
    std::string logged(const std::string& text) const {
        const std::vector<std::string> found = all_logged(text);
        return found.empty() ? std::string() : found.front();
    }

    std::uintmax_t log_size() const {
        std::error_code missing;
        const std::uintmax_t size = std::filesystem::file_size(folder_ / "nfsu.log", missing);
        return missing ? 0 : size;
    }
    std::string name() const { return folder_.filename().string(); }

private:
    void start(const std::vector<char*>& argv) {
        pid_ = fork();
        if (pid_ != 0) return;
        execv(argv[0], argv.data());
        _exit(127);
    }

    std::filesystem::path folder_;
    pid_t pid_ = -1;
};

// Waits until the log of every game has `times` lines with the text, the last one followed by something. `meanwhile`
// runs between the looks.
inline bool wait_for_logs(const std::vector<const HiddenGame*>& games, const std::string& text,
                          const std::function<void()>& meanwhile = {}, size_t times = 1) {
    using Clock = std::chrono::steady_clock;
    struct Grown {
        std::uintmax_t size = 0;
        Clock::time_point at;
    };
    const Clock::time_point start = Clock::now();
    std::vector<Grown> grown(games.size(), Grown{0, start});
    while (Clock::now() - start < kLongestWait) {
        if (meanwhile) meanwhile();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        bool all = true;
        for (size_t i = 0; i < games.size(); ++i) {
            const std::vector<std::string> found = games[i]->all_logged(text);
            if (found.size() >= times && !found[times - 1].empty()) continue;
            all = false;
            if (const std::uintmax_t size = games[i]->log_size(); size != grown[i].size) {
                grown[i] = {size, Clock::now()};
            } else if (Clock::now() - grown[i].at > kQuietLimit) {
                std::printf("     %s: nothing new in the log for %d s, still waiting for \"%s\"\n",
                            games[i]->name().c_str(), int(kQuietLimit.count()), text.c_str());
                return false;
            }
        }
        if (all) return true;
    }
    std::printf("     no \"%s\" after %d s\n", text.c_str(), int(kLongestWait.count()));
    return false;
}

}  // namespace nfsu::test
