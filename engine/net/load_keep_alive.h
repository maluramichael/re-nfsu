#pragma once
// Signs of life while the game loads and nobody calls update() of the session: a thread sends the same packets again
// and again. It dies with the program, so the others still notice a game that is really gone (net/link.h).
#include <atomic>
#include <thread>
#include <vector>

#include "net/transport.h"

namespace nfsu::net {

class LoadKeepAlive {
public:
    // Every interval seconds, the first time at once. The line must live longer, and until the destructor nobody else
    // may use it.
    LoadKeepAlive(DatagramTransport& line, std::vector<Datagram> packets, double interval);
    LoadKeepAlive(const LoadKeepAlive&) = delete;
    LoadKeepAlive& operator=(const LoadKeepAlive&) = delete;
    LoadKeepAlive(LoadKeepAlive&&) = delete;
    LoadKeepAlive& operator=(LoadKeepAlive&&) = delete;
    ~LoadKeepAlive();

private:
    void run() const;

    DatagramTransport& line_;
    std::vector<Datagram> packets_;
    double interval_;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

}  // namespace nfsu::net
