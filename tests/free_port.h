#pragma once
// A UDP port for a hidden game that hosts, so that tests in several processes do not meet. Not on Windows.
#include <unistd.h>

#include <cstdint>
#include <stdexcept>

#include "platform/udp_socket.h"

namespace nfsu::test {

// Below the ports that Linux (from 32768) and macOS (from 49152) give to sockets that ask for any port. So no such
// socket can take the port before the game opens it.
constexpr int kFirstTestPort = 20000;
constexpr int kTestPorts = 12000;

// The search starts at the process id: test programs that run at the same time look at different ports.
inline uint16_t free_port() {
    for (int i = 0; i < kTestPorts; ++i) {
        const auto port = static_cast<uint16_t>(kFirstTestPort + (getpid() + i) % kTestPorts);
        try {
            const UdpSocket probe({0, port});
            return port;
        } catch (const std::runtime_error&) {
            continue;  // taken
        }
    }
    throw std::runtime_error("no free UDP port for the test");
}

}  // namespace nfsu::test
