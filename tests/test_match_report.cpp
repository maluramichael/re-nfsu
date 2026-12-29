// The anonymous match report (netrace/match_log.h): what the host collects about a race, and the setting. Two games
// over a made-up line, without game data.
#include <memory>
#include <string>
#include <vector>

#include "check.h"
#include "config/settings.h"
#include "fake_network.h"
#include "netrace/match_log.h"

namespace nfsu::test {
namespace {

using netrace::MatchLog;
using netrace::NetGame;
using re::match::Ending;

constexpr double kFrame = 1.0 / 60;
constexpr bool kFinal = true, kNoResult = false;  // whether the result of the race is final
const net::NetAddress kHost{0xc6336401u, 3658};

netrace::CarDescription car() {
    netrace::CarDescription car;
    car.car = "PEUGOT";
    return car;
}

// A host and one player in the same race, the host watched by a MatchLog.
struct Race {
    explicit Race(netrace::RacePlan plan = {}) {
        network.delay = 0.05;
        netrace::HostSettings settings;
        settings.player_name = "Boss";
        host = std::make_unique<NetGame>(host_socket, settings, car());
        player = std::make_unique<NetGame>(player_socket, kHost, net::JoinRequest{0, "Guest"}, car());
        run(5);
        plan.track = 1001;
        host->announce(plan);
        run(1);
        host->report_loaded();
        player->report_loaded();
        run(10);
    }
    void run(double seconds) {
        for (const double end = network.now + seconds; network.now < end; network.now += kFrame) {
            host->update(network.now);
            if (player) player->update(network.now);
            log.watch(*host, network.now);
        }
    }

    FakeNetwork network;
    FakeSocket host_socket{network, kHost};
    FakeSocket player_socket{network, {0xc6336402u, 40000}};
    std::unique_ptr<NetGame> host, player;
    MatchLog log;
};

}  // namespace

NFSU_TEST(match_report_of_a_race) {
    netrace::RacePlan plan;
    plan.knockout = true;
    Race race(plan);
    race.run(100);
    const std::optional<re::match::Record> r = race.log.take("1.0", kFinal);
    check(r.has_value(), "the host has a record");
    if (!r) return;
    check(r->game == "nfsu" && r->version == "1.0" && r->mode == "knockout" && r->players == 2, "what was played");
    check(r->duration_seconds > 90 && r->duration_seconds < 120,
          "from the start signal on: " + std::to_string(r->duration_seconds));
    check(r->ping_ms >= 80 && r->ping_ms <= 150 && r->ping95_ms >= r->ping_ms,
          "a line of 50 ms: " + std::to_string(r->ping_ms) + ", " + std::to_string(r->ping95_ms));
    check(r->lost_percent == 0 && r->ending == Ending::Finished, "nothing lost, finished");
    check(!re::match::encode(*r).empty(), "and it can be sent");
    check(!race.log.take("1.0", kFinal), "only once per race");
}

NFSU_TEST(match_report_of_a_race_that_breaks_off) {
    Race left_by_host;
    const std::optional<re::match::Record> host_left = left_by_host.log.take("1.0", kNoResult);
    check(host_left && host_left->ending == Ending::HostLeft, "the host goes before the result");

    Race goodbye;
    goodbye.player->close();
    goodbye.run(2);
    const std::optional<re::match::Record> left = goodbye.log.take("1.0", kFinal);
    check(left && left->ending == Ending::Finished && left->players == 2, "a player who leaves is no broken line");

    Race broken;
    broken.player.reset();  // gone without a word
    broken.run(30);
    const std::optional<re::match::Record> lost = broken.log.take("1.0", kFinal);
    check(lost && lost->ending == Ending::ConnectionLost, "a player who is silent for 20 s is a lost connection");
}

NFSU_TEST(match_report_counts_lost_packets) {
    Race race;
    race.network.loss = 0.2;
    race.run(60);
    const std::optional<re::match::Record> r = race.log.take("1.0", kFinal);
    check(r && r->lost_percent > 5 && r->lost_percent < 40,
          "a line that loses 20 %: " + std::to_string(r ? r->lost_percent : -1));
}

NFSU_TEST(match_report_setting) {
    Settings s;
    check(!s.match_report, "off for a new installation");
    parse_settings(format_settings(s), s);
    check(!s.match_report && format_settings(s).find("match_report = 0") != std::string::npos, "and written as off");
    parse_settings("match_report = 1", s);
    check(s.match_report, "read from nfsu.ini");
}

}  // namespace nfsu::test
