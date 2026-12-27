#pragma once
// The whole program, hidden, for tests with several of them. Not on Windows.
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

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

    std::filesystem::path folder_;
    pid_t pid_ = -1;
};

}  // namespace nfsu::test
