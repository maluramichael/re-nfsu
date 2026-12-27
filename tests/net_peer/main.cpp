// The second game of the test net_two_processes (tests/test_game_session.cpp): joins the host on this computer, answers
// its messages and ends as it is told.
//   nfsu_net_peer <port>
// "leave": says goodbye. "vanish": ends without a word, like a crash.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include <thread>

#include "net/session.h"
#include "platform/udp_socket.h"

namespace {

constexpr uint32_t kLoopback = 0x7f000001;
constexpr double kLongestRun = 15;  // seconds

int play(uint16_t port) {
    using namespace nfsu;
    UdpSocket socket({kLoopback, 0});
    net::GameClient client(socket, {kLoopback, port}, {1, "Peer"});
    const auto start = std::chrono::steady_clock::now();
    for (;;) {
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        if (now > kLongestRun) return 2;
        for (const net::SessionEvent& e : client.update(now)) {
            if (e.kind == net::SessionEvent::Kind::Ended) return 3;
            if (e.kind != net::SessionEvent::Kind::Message) continue;
            const std::string text(e.data.begin(), e.data.end());
            if (text == "vanish") std::_Exit(0);
            if (text == "leave") {
                client.close();
                return 0;
            }
            const std::string answer = "answer to " + text;
            client.send_message({answer.begin(), answer.end()});
        }
        client.send_state({42});
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return argc == 2 ? play(uint16_t(std::strtoul(argv[1], nullptr, 10))) : 1;
    } catch (const std::exception& e) {
        std::printf("nfsu_net_peer: %s\n", e.what());
        return 1;
    }
}
