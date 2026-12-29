#include "net/load_keep_alive.h"

#include <chrono>
#include <system_error>
#include <utility>

namespace nfsu::net {

namespace {

// The destructor waits at most this long. No condition variable: Windows XP has none.
constexpr std::chrono::milliseconds kNap{20};

}  // namespace

LoadKeepAlive::LoadKeepAlive(DatagramTransport& line, std::vector<Datagram> packets, double interval)
    : line_(line), packets_(std::move(packets)), interval_(interval) {
    if (packets_.empty()) return;
    try {
        thread_ = std::thread([this] { run(); });
    } catch (const std::system_error&) {
        return;  // no thread: a short load works without it
    }
}

LoadKeepAlive::~LoadKeepAlive() {
    if (!thread_.joinable()) return;
    stop_ = true;
    thread_.join();
}

void LoadKeepAlive::run() const {
    using Clock = std::chrono::steady_clock;
    while (!stop_) {
        for (const Datagram& p : packets_) line_.send(p.addr, p.data);
        const auto next = Clock::now() + std::chrono::duration<double>(interval_);
        while (!stop_ && Clock::now() < next) std::this_thread::sleep_for(kNap);
    }
}

}  // namespace nfsu::net
