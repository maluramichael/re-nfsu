// The part of DrivenGame that is the same on every system: reading the log.
#include "driven_game.h"

#include <chrono>
#include <thread>

#include "wait_limits.h"

namespace nfsu::test {
namespace {
constexpr std::chrono::milliseconds kStep{100};  // poll of the log
}

std::string DrivenGame::log() const {
    return read_text_file(log_path_).value_or(std::string());
}

bool DrivenGame::wait(const std::string& text) {
    using Clock = std::chrono::steady_clock;
    const Clock::time_point start = Clock::now();
    Clock::time_point grown = start;
    size_t size = 0;
    while (Clock::now() - start < kLongestWait && Clock::now() - grown < kQuietLimit) {
        const std::string now = log();
        const size_t at = now.find(text, seen_);
        if (at != std::string::npos) {
            seen_ = at + text.size();
            return true;
        }
        if (!running()) return false;
        if (now.size() != size) size = now.size(), grown = Clock::now();
        std::this_thread::sleep_for(kStep);
    }
    return false;
}

}  // namespace nfsu::test
