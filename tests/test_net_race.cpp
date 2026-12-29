// Whole races between games in memory: every game has its own simulation and its own clock, and what they tell each
// other goes over a line with 100 ms delay and 2 % loss (engine/netrace).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "check.h"
#include "fake_network.h"
#include "netrace/net_race.h"

using namespace nfsu;
using namespace nfsu::netrace;
using nfsu::test::check;
using nfsu::test::FakeNetwork;
using nfsu::test::FakeSocket;
using nfsu::test::kHostAddress;

namespace {

constexpr double kFrame = 1.0 / 60;

CarDescription car_of(uint8_t number) {
    CarDescription car;
    car.car = number == 0 ? "RX7" : number == 1 ? "CIVIC" : "GOLF";
    car.upgrades = UpgradeSpec::all(number % 3);
    return car;
}

// One of the games. Its clock is ahead of the others by some seconds.
struct Game {
    Game(FakeNetwork& network, uint8_t number)
        : address(number == 0 ? kHostAddress : net::NetAddress{0xc6336401u + number, 40000}),
          socket(network, address),
          clock_ahead(number * 3.7) {
        const std::string name = "Player" + std::to_string(number);
        if (number == 0) {
            HostSettings settings;
            settings.player_name = name;
            net = std::make_unique<NetGame>(socket, settings, car_of(number));
        } else {
            net = std::make_unique<NetGame>(socket, kHostAddress, net::JoinRequest{0, name}, car_of(number));
        }
    }

    void load(const std::string& data, bool slides) {
        RaceSetup setup = make_race_setup(*net);
        setup.autodrive = !slides;
        simulation = std::make_unique<RaceSimulation>(data, setup);
        race = std::make_unique<NetRace>(*net, *simulation);
        if (slides) slider = std::make_unique<AiDriver>(simulation->race().route());
    }
    void frame(double now) const {
        if (gone) return;
        net->update(now + clock_ahead);
        if (slider) slide();
        if (race) race->update();
    }
    // Follows the route and turns too hard into bends with handbrake and throttle: long slides, so that the points do
    // not hang on a single lucky one.
    void slide() const {
        const VehicleState car = simulation->state_of(0);
        const DriveControls d =
            slider->update(car, static_cast<float>(kFrame), simulation->race().state() == RaceState::Running);
        VehicleControls c;
        const bool sliding = car.speed() > 12 && std::fabs(d.steer) > 0.3f;
        c.throttle = sliding ? 1.0f : d.throttle;
        c.steer = std::clamp(d.steer * 2.0f, -1.0f, 1.0f);
        c.handbrake = sliding ? 1.0f : 0.0f;
        simulation->set_player_controls(c);
    }

    net::NetAddress address;
    FakeSocket socket;
    double clock_ahead;
    bool gone = false;  // switched off without a word
    std::unique_ptr<NetGame> net;
    std::unique_ptr<RaceSimulation> simulation;
    std::unique_ptr<NetRace> race;
    std::unique_ptr<AiDriver> slider;
};

struct Meeting {
    Meeting(const std::string& data, size_t count, const RacePlan& plan, bool last_one_slides = false) {
        network.delay = 0.1;
        network.loss = 0.02;
        for (size_t i = 0; i < count; ++i) games.push_back(std::make_unique<Game>(network, static_cast<uint8_t>(i)));
        run(20, [&] { return games[0]->net->player_count() == count && games[0]->net->ready(); });
        games[0]->net->announce(plan);
        run(20, [&] { return all([](const Game& g) { return g.net->plan().has_value(); }); });
        check(all([](const Game& g) { return g.net->plan().has_value(); }), "everybody knows the plan");
        for (const auto& g : games) g->load(data, last_one_slides && g == games.back());
    }

    template <class Until>
    void run(double seconds, Until until) {
        for (const double end = network.now + seconds; network.now < end && !until(); network.now += kFrame) {
            for (const auto& g : games) g->frame(network.now);
            watch_distance();
        }
    }
    template <class Test>
    bool all(Test test) const {
        for (const auto& g : games)
            if (!g->gone && !test(*g)) return false;
        return true;
    }
    void run_to_the_end(double seconds) {
        run(seconds, [&] { return all([](const Game& g) { return g.race->table().complete; }); });
        run(1, [] { return false; });
    }
    // How far the car of the host is from its place in the game of player 1.
    void watch_distance() {
        if (games.size() < 2 || !games[1]->race || games[0]->gone || games[1]->gone) return;
        const std::optional<double> clock = games[0]->net->race_clock();
        if (!clock || *clock < 0) return;
        const Vec3 d = games[0]->simulation->racer(0).vehicle->position() -
                       games[1]->simulation->racer(*games[1]->race->racer_of(0)).vehicle->position();
        const double distance = std::sqrt(static_cast<double>(dot(d, d)));
        distance_sum += distance;
        ++distance_count;
        if (distance > 3) ++far_apart;
    }

    FakeNetwork network;
    std::vector<std::unique_ptr<Game>> games;
    double distance_sum = 0;
    int distance_count = 0, far_apart = 0;
};

std::string text_of(const RaceTable& table) {
    std::string out;
    for (size_t i = 0; i < table.players.size(); ++i) {
        if (!table.players[i]) continue;
        const PlayerResult& r = *table.players[i];
        char line[96];
        std::snprintf(line, sizeof(line), "%d. player %d ending %d %.3f s %.0f points; ", int(r.place), int(i),
                      static_cast<int>(r.ending), to_seconds(r.time), double(r.points));
        out += line;
    }
    return out;
}

void check_same_result(const Meeting& m, const std::string& mode) {
    std::string first;
    for (const auto& g : m.games) {
        if (g->gone) continue;
        const std::string result = text_of(g->race->table());
        if (first.empty()) {
            first = result;
            std::printf("     %s: %s\n", mode.c_str(), result.c_str());
        }
        check(g->race->table().complete, mode + ": the race is over in every game");
        check(result == first, mode + ": the same result in every game: " + result);
        // What the race display and the result page read.
        for (uint8_t p = 0; p < net::kMaxPlayers; ++p) {
            const auto racer = g->race->racer_of(p);
            if (!racer) continue;
            const RacerStatus& s = g->simulation->race().racer(*racer);
            check(
                s.finished && s.finish_place == int(g->race->table().players[p]->place) && s.position == s.finish_place,
                mode + ": and the simulation has the places too");
        }
    }
    const double mean = m.distance_sum / m.distance_count;
    std::printf("     %s: %.2f m between both games on average, %d of %d frames above 3 m\n", mode.c_str(), mean,
                m.far_apart, m.distance_count);
    check(mean < 1.5, mode + ": the cars are at the same place in both games");
}

RacePlan plan_of(uint16_t track, uint8_t laps, DriveMode mode = DriveMode::Street) {
    RacePlan plan;
    plan.track = track;
    plan.laps = laps;
    plan.mode = mode;
    plan.seed = 3;
    return plan;
}

}  // namespace

NFSU_TEST_DATA(net_race_circuit) {
    Meeting m(game_dir, 2, plan_of(1001, 1));
    m.run(30, [&] { return m.games[1]->net->race_clock().value_or(-1) > 0.5; });
    const double apart = *m.games[0]->net->race_clock() - *m.games[1]->net->race_clock();
    check(std::fabs(apart) < 0.02, "both games start at the same moment: " + std::to_string(apart) + " s apart");
    m.run_to_the_end(400);
    check_same_result(m, "circuit");
}

NFSU_TEST_DATA(net_race_sprint) {
    Meeting m(game_dir, 2, plan_of(1102, 1));
    m.run_to_the_end(400);
    check_same_result(m, "sprint");
}

NFSU_TEST_DATA(net_race_drag) {
    Meeting m(game_dir, 2, plan_of(1201, 1, DriveMode::Drag));
    m.run_to_the_end(200);
    check_same_result(m, "drag");
}

NFSU_TEST_DATA(net_race_drift) {
    Meeting m(game_dir, 2, plan_of(1301, 3, DriveMode::Drift), true);
    m.run_to_the_end(400);
    check_same_result(m, "drift");
    check(m.games[0]->race->table().players[1]->points > 0, "the sliding car has points");
    for (const auto& g : m.games) {
        const auto board = g->simulation->drift()->leaderboard();
        check(board.size() == 2, "the board has the two players and nobody else");
        for (const DriftScore& s : board) {
            const auto& table = g->race->table().players;
            const size_t player = s.human ? *g->net->self() : 1 - *g->net->self();
            check(s.points == table[player]->points, "with the points of the result: " + std::to_string(s.points));
        }
    }
}

NFSU_TEST_DATA(net_race_knockout) {
    RacePlan plan = plan_of(1001, 2);
    plan.knockout = true;
    Meeting m(game_dir, 3, plan);
    m.run_to_the_end(600);
    check_same_result(m, "knockout");
    int out = 0;
    for (const auto& r : m.games[0]->race->table().players) out += r && r->ending == Ending::KnockedOut;
    check(out == 2, "two of three are knocked out: " + std::to_string(out));
}

NFSU_TEST_DATA(net_race_player_leaves) {
    Meeting m(game_dir, 3, plan_of(1001, 1));
    m.run(40, [&] { return m.games[0]->simulation->race().race_time() > 15; });
    m.games[2]->gone = true;
    m.run_to_the_end(400);
    check_same_result(m, "player leaves");
    const auto& left = m.games[1]->race->table().players[2];
    check(left && left->ending == Ending::Disconnected && left->place == 3, "who leaves is last");
}

NFSU_TEST_DATA(net_race_host_leaves) {
    Meeting m(game_dir, 2, plan_of(1001, 1));
    m.run(40, [&] { return m.games[0]->simulation->race().race_time() > 15; });
    m.games[0]->gone = true;
    m.run_to_the_end(400);
    const RaceTable& table = m.games[1]->race->table();
    std::printf("     host leaves: %s\n", text_of(table).c_str());
    check(table.complete && table.players[1]->ending == Ending::Finished && table.players[1]->place == 1,
          "the player drives his race to the end alone");
    check(table.players[0]->ending == Ending::Disconnected && table.players[0]->place == 2, "the host counts as gone");
}
