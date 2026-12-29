// What the performance display shows in a network game: two games with a line of 100 ms one way (-net-line 100,0)
// measure 200 ms there and back, on both sides and also after the start of the race, when the clock no longer moves.
#include <string>

#include "check.h"
#include "fake_network.h"
#include "netrace/bad_line.h"
#include "netrace/net_game.h"
#include "re/perf.h"

using namespace nfsu;
using namespace nfsu::netrace;
using nfsu::test::check;
using nfsu::test::FakeNetwork;
using nfsu::test::FakeSocket;
using nfsu::test::kHostAddress;

NFSU_TEST(net_latency_of_a_slow_line) {
    constexpr double kFrame = 1.0 / 60;
    FakeNetwork network;
    FakeSocket host_socket(network, kHostAddress), player_socket(network, {0xc6336402, 40000});
    BadLine host_line(host_socket, {0.1, 0}, 1), player_line(player_socket, {0.1, 0}, 2);
    HostSettings settings;
    settings.player_name = "Host";
    NetGame host(host_line, settings, {});
    NetGame player(player_line, kHostAddress, net::JoinRequest{0, "Player"}, {});

    re::perf::Display perf;
    perf.set_level(re::perf::Level::Detailed);
    const auto run = [&](double seconds) {
        for (const double end = network.now + seconds; network.now < end; network.now += kFrame) {
            host_line.update(network.now);
            player_line.update(network.now);
            host.update(network.now);
            player.update(network.now);
            perf.peer("Player", host.round_trip_ms(1).value_or(-1));
            const net::Traffic t = host.traffic();
            perf.packets(t.sent, t.received, static_cast<std::int64_t>(t.lost));
            perf.frame(network.now);
        }
    };
    // 200 ms of the line, plus at most a frame of waiting at each of the two ends.
    const auto about_200 = [](const std::optional<double>& ms) { return ms && *ms >= 195 && *ms <= 240; };
    const auto both = [&](const std::string& when) {
        const auto there = host.round_trip_ms(1), back = player.round_trip_ms(0);
        check(about_200(there), when + ": the host sees the player at " + std::to_string(there.value_or(-1)) + " ms");
        check(about_200(back), when + ": the player sees the host at " + std::to_string(back.value_or(-1)) + " ms");
    };

    run(4);
    both("waiting");
    check(!host.round_trip_ms(0) && !player.round_trip_ms(1), "no latency to oneself or to another player");

    host.announce({});
    run(1);
    host.report_loaded();
    player.report_loaded();
    run(8);
    check(player.race_clock().value_or(-1) > 0, "the race has started");
    both("racing");

    const net::Traffic t = player.traffic();
    check(t.sent > 100 && t.received > 100 && t.lost == 0, "about 10 packets a second, none lost");
    std::string text;
    for (const std::string& line : perf.lines()) text += line + " | ";
    check(text.find("player  2") != std::string::npos && text.find("out 1") != std::string::npos, "shown: " + text);

    player_socket.muted = host_socket.muted = true;
    run(4);
    check(!host.round_trip_ms(1) && !player.round_trip_ms(0), "a silent connection has no latency");
}
