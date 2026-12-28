// Traffic at junctions and before crests (docs/module-traffic.md, "Junctions" and "Crests").
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "assets/road_network.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "game/lane_path.h"
#include "game/race.h"
#include "game/race_simulation.h"
#include "game/traffic.h"
#include "game/traffic_junctions.h"
#include "physics/car_info.h"
#include "physics/track_collision.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr bool kRunning = true;  // the race has started
constexpr bool kReverse = false;
constexpr int kMiddle = 20;  // node of the made up roads that lies on the junction

// 41 nodes with 10 m between them, one lane in each direction, edges 6 m left and 8 m right of the nodes.
RoadSection straight_road(int id, Vec3 forward) {
    RoadSection s;
    s.id = id;
    s.lanes[0] = s.lanes[kTrafficLanes] = true;
    for (int i = 0; i <= 2 * kMiddle; ++i) {
        RoadNode n;
        n.position = forward * (10.0f * float(i - kMiddle));
        n.forward = forward;
        n.backward = forward * -1.0f;
        n.width_left = 6;
        n.width_right = 8;
        n.lane_offset[0] = n.lane_offset[kTrafficLanes] = 2;
        n.lane_speed[0] = n.lane_speed[kTrafficLanes] = 20;
        n.flags = 31u << 20;
        s.nodes.push_back(n);
    }
    return s;
}

// Two roads that cross in the origin, the first one of the junction runs along x.
RoadNetwork made_up_crossing() {
    RoadNetwork net;
    net.sections = {straight_road(100, {1, 0, 0}), straight_road(1, {0, 1, 0})};
    net.section_index[100] = 0;
    net.section_index[1] = 1;
    for (RoadSection& s : net.sections) s.nodes[kMiddle].flags = 0;
    RoadJunction j;
    j.type = 1;
    j.section[0] = 100;
    j.section[1] = 1;
    j.node[0] = j.node[1] = kMiddle;
    net.junctions.push_back(j);
    return net;
}

struct Env {
    TrackInfo info;
    TrackData data;
    std::unique_ptr<TrackCollision> collision;
    std::unique_ptr<Race> race;
    RoadNetwork network;
    std::vector<CarInfo> cars;
    std::vector<TrafficKind> kinds;

    Env(const std::string& game_dir, const ChunkFile& globalb, const TrackInfo& track) : info(track) {
        cars = load_car_infos(globalb);
        kinds = traffic_kinds(load_car_types(globalb), track.id);
        const ChunkFile trackb = ChunkFile::load(path_join(game_dir, info.trackb_path()));
        data = load_track_data(trackb);
        collision = std::make_unique<TrackCollision>(TrackCollision::load(trackb));
        network = load_road_network(trackb);
        race = std::make_unique<Race>(data, RaceConfig::for_track(info, 1, kReverse), collision.get());
    }

    std::unique_ptr<Traffic> make(int level, const TrafficRacer& player) const {
        TrafficSetup setup;
        setup.level = level;
        setup.seed = 7;
        setup.start_distance = player.route_distance;
        return std::make_unique<Traffic>(network, data.zones, info, race->route(), *collision, kinds, cars, setup,
                                         std::vector<TrafficRacer>{player});
    }
};

// Calls use for every track that has junctions.
template <typename Use>
void each_track_with_junctions(const std::string& game_dir, Use use) {
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    std::vector<std::string> seen;
    for (const TrackInfo& info : load_track_infos(globalb)) {
        const std::string path = info.trackb_path();
        if (std::find(seen.begin(), seen.end(), path) != seen.end() || !file_exists(path_join(game_dir, path)))
            continue;
        seen.push_back(path);
        const Env env(game_dir, globalb, info);
        if (!env.network.junctions.empty()) use(env);
    }
}

// A player far above the road (the route itself is flat, z = 0): the traffic is placed around it but does not see it as
// an obstacle.
TrafficRacer hovering_at(const Env& env, float distance, float speed) {
    const RouteSample at = env.race->route().smooth_at(distance);
    TrafficRacer r;
    r.position = at.point + Vec3{0, 0, 5000};
    r.velocity = at.tangent * speed;
    r.route_distance = at.distance;
    return r;
}

int first_lane(const RoadSection& s, int side) {
    for (int l = 0; l < kTrafficLanes; ++l)
        if (s.has_lane(side, l)) return l;
    return -1;
}

// Node about metres before the junction in the direction of travel.
int node_before(const RoadSection& s, int junction_node, int side, float metres) {
    const int back = side == 0 ? -1 : 1;
    int node = junction_node;
    while (metres > 0 && node + back >= 0 && node + back < int(s.nodes.size())) {
        const Vec3 step = s.nodes[size_t(node + back)].position - s.nodes[size_t(node)].position;
        metres -= std::hypot(step.x, step.y);
        node += back;
    }
    return node;
}

bool overlap(const Vehicle& a, const Vehicle& b) {
    const Vec3 rel = b.position() - a.position();
    const Vec3 f = a.forward();
    const float along = std::fabs(rel.x * f.x + rel.y * f.y), across = std::fabs(rel.x * f.y - rel.y * f.x);
    const Vec3 sa = a.info().dimensions * 0.5f, sb = b.info().dimensions * 0.5f;
    return std::fabs(rel.z) < 3 && along < sa.x + sb.y && across < sa.y + sb.x;
}

struct Meeting {
    bool possible = false;
    bool touched = false;
    bool through[2] = {};
    float slowest[2] = {99, 99};  // before the junction
};

// One car on each road of junction j, both about 70 m before it.
Meeting meet(const Env& env, const RoadJunction& j, const int (&side)[2]) {
    Meeting m;
    const RoadSection* roads[2] = {env.network.section(j.section[0]), env.network.section(j.section[1])};
    const TrafficRacer player = hovering_at(env, roads[1]->nodes[size_t(j.node[1])].route_distance, 0);
    const std::unique_ptr<Traffic> t = env.make(2, player);
    for (int r = 0; r < 2; ++r)
        if (!roads[r]->has_side(side[r])) return m;
    if (t->size() < 2) return m;
    m.possible = true;
    for (int r = 0; r < 2; ++r)
        t->put(size_t(r), roads[r]->id, node_before(*roads[r], j.node[r], side[r], 70), side[r],
               first_lane(*roads[r], side[r]), 15);
    for (int s = 0; s < 60 * 40 && !(m.through[0] && m.through[1]); ++s) {
        t->step(kDt, {player}, kRunning);
        for (int r = 0; r < 2; ++r) {
            const TrafficCar& c = t->car(size_t(r));
            const int node = c.path.node(), at = j.node[r];
            m.through[r] =
                m.through[r] || c.path.section().id != roads[r]->id || (side[r] == 0 ? node > at + 1 : node < at - 1);
            if (!m.through[r]) m.slowest[r] = (std::min)(m.slowest[r], c.speed);
        }
        if (!m.through[0] && !m.through[1]) m.touched |= overlap(*t->car(0).vehicle, *t->car(1).vehicle);
    }
    return m;
}

bool stands(const TrafficCar& c) {
    return c.state == TrafficState::Driving && c.speed < 0.3f;
}

// Longest time in seconds a car stood that is neither parked nor hit, and how long of it no other car
// within 60 m moved: then it waits for nobody, that is a jam.
struct Standstill {
    float longest = 0, jam = 0;
    std::vector<float> now, blocked;

    void look(const Traffic& t) {
        now.resize(t.size());
        blocked.resize(t.size());
        for (size_t i = 0; i < t.size(); ++i) {
            const bool still = stands(t.car(i));
            now[i] = still ? now[i] + kDt : 0;
            blocked[i] = still && !somebody_moves_near(t, i) ? blocked[i] + kDt : 0;
            longest = (std::max)(longest, now[i]);
            jam = (std::max)(jam, blocked[i]);
        }
    }

    static bool somebody_moves_near(const Traffic& t, size_t self) {
        const Vec3 here = t.car(self).vehicle->position();
        for (size_t k = 0; k < t.size(); ++k) {
            const Vec3 p = t.car(k).vehicle->position();
            if (t.car(k).state == TrafficState::Driving && t.car(k).speed > 1 &&
                std::hypot(p.x - here.x, p.y - here.y) < 60)
                return true;
        }
        return false;
    }
};

// How many cars passed the end node of their side street, and how many metres the farthest one drove on behind it.
struct PastStreetEnd {
    int cars = 0;
    float farthest = 0;

    void watch(const Traffic& t, std::vector<float>& behind) {
        behind.resize(t.size());
        for (size_t i = 0; i < t.size(); ++i) {
            const TrafficCar& c = t.car(i);
            if (c.state != TrafficState::Driving || !c.past_end_node) {
                behind[i] = 0;
                continue;
            }
            cars += behind[i] == 0;
            behind[i] += (std::max)(c.speed * kDt, 1e-6f);
            farthest = (std::max)(farthest, behind[i]);
        }
    }
};

}  // namespace

NFSU_TEST(traffic_junction_right_of_way) {
    const RoadNetwork net = made_up_crossing();
    TrafficJunctions junctions(net);
    const LanePath first(net, 0, kMiddle - 5, 0, 0), second(net, 1, kMiddle - 5, 0, 0);
    // The edge of the other road, 12 m and half a car before the node. Seen from the first road the second one
    // reaches 6 m (its left edge) towards the car, the other way round it is the right edge with 8 m.
    const auto a = junctions.approach(first, 10, 2), b = junctions.approach(second, 10, 2);
    check(a && a->road == 0 && std::fabs(a->distance - (50 - 6 - 12 - 2)) < 0.1f, "stop line of the first road");
    check(b && b->road == 1 && std::fabs(b->distance - (50 - 8 - 12 - 2)) < 0.1f, "stop line of the second road");
    check(!junctions.approach(LanePath(net, 0, kMiddle + 1, 0, 0), 10, 2), "no junction behind the node");
    check(!junctions.approach(LanePath(net, 0, 0, 0, 0), 10, 2), "a junction 200 m away is out of sight");
    if (!a || !b) return;

    junctions.enter(0, {0, 0, 25}, 10);
    junctions.enter(1, {0, 1, 5}, 10);
    check(!junctions.may_pass({0, 1, 5}), "the second road waits for a car that comes in 2.5 s");
    check(junctions.crossing(0, 1), "crossing cars before their lines are no obstacles");
    junctions.enter(0, {0, 0, 35}, 10);
    check(junctions.may_pass({0, 1, 5}), "3.5 s are enough");
    check(!junctions.may_pass({0, 0, 35}), "then the first road waits until the junction is free");
    junctions.release();
    check(!junctions.may_pass({0, 0, 35}), "a car within 12 m of its line keeps the junction");
    junctions.enter(1, {0, 1, -5}, 10);
    check(!junctions.crossing(0, 1), "a car behind its line is an obstacle");
    junctions.leave(1);
    junctions.release();
    check(junctions.may_pass({0, 0, 35}), "free again after it left");
}

NFSU_TEST(traffic_brakes_before_crest) {
    RoadNetwork net = made_up_crossing();
    const float cruise = 24.5865f;
    const auto speed_at = [&](int node, int side) { return crest_speed(LanePath(net, 0, node, side, 0), 20, cruise); };
    check(speed_at(2, 0) == cruise, "a level road does not slow down");
    // Uphill to node 10, downhill behind it.
    for (int i = 0; i < 2 * kMiddle; ++i) {
        net.sections[0].nodes[size_t(i)].slope[0] = i < 10 ? 0.08f : -0.08f;
        net.sections[0].nodes[size_t(i) + 1].slope[1] = i < 10 ? -0.08f : 0.08f;
    }
    check(speed_at(5, 0) == cruise, "40 m before the crest nothing yet");
    check(speed_at(7, 0) > 10 && speed_at(7, 0) < cruise, "20 m before it between 10 m/s and the cruise speed");
    check(std::fabs(speed_at(8, 0) - 10) < 0.01f, "10 m/s from 10 m on");
    check(speed_at(10, 0) == cruise, "over the crest");
    check(std::fabs(speed_at(12, 1) - 10) < 0.01f, "the same from the other side");
    for (RoadNode& n : net.sections[0].nodes) n.slope[0] *= 0.5f;
    check(speed_at(8, 0) == cruise, "a crest of 8 percent is no crest");
}

NFSU_TEST_DATA(traffic_junctions_all_tracks) {
    int junctions = 0, meetings = 0, touched = 0, stuck = 0, first_waited = 0, second_waited = 0, other_type = 0;
    each_track_with_junctions(game_dir, [&](const Env& env) {
        for (const RoadJunction& j : env.network.junctions) {
            ++junctions;
            other_type += j.type != 1;
            for (int k = 0; k < 4; ++k) {
                const Meeting m = meet(env, j, {k & 1, k >> 1});
                if (!m.possible) continue;
                ++meetings;
                touched += m.touched;
                stuck += !m.through[0] || !m.through[1];
                first_waited += m.slowest[0] < 1;
                second_waited += m.slowest[1] < 1;
                if (m.touched || !m.through[0] || !m.through[1])
                    std::printf("     %d section %d/%d sides %d %d: touched %d, through %d %d\n", env.info.id,
                                j.section[0], j.section[1], k & 1, k >> 1, m.touched, m.through[0], m.through[1]);
            }
        }
    });
    std::printf("     %d junctions, %d meetings, first road stopped %d times, second road %d times\n", junctions,
                meetings, first_waited, second_waited);
    check(junctions == 49 && other_type == 0, "49 junctions, all of type 1");
    check(meetings > junctions, "cars meet at the junctions");
    check(touched == 0, "no crash in the crossing (" + std::to_string(touched) + ")");
    check(stuck == 0, "both cars get through (" + std::to_string(stuck) + " stuck)");
    check(second_waited > first_waited, "the first road has the right of way");
}

NFSU_TEST_DATA(traffic_node_slopes_match_heights) {
    int nodes = 0, wrong = 0;
    each_track_with_junctions(game_dir, [&](const Env& env) {
        for (const RoadSection& s : env.network.sections)
            for (size_t i = 0; i + 1 < s.nodes.size(); ++i) {
                const Vec3 d = s.nodes[i + 1].position - s.nodes[i].position;
                const float run = std::hypot(d.x, d.y);
                if (run < 1) continue;
                ++nodes;
                wrong += std::fabs(s.nodes[i].slope[0] - d.z / run) > 0.02f ||
                         std::fabs(s.nodes[i + 1].slope[1] + d.z / run) > 0.02f;
            }
    });
    check(nodes > 1000 && wrong * 100 < nodes, "slopes of the nodes match their heights (" + std::to_string(wrong) +
                                                   " of " + std::to_string(nodes) + " differ)");
}

NFSU_TEST_DATA(traffic_long_run_without_jams) {
    each_track_with_junctions(game_dir, [&](const Env& env) {
        const Route& route = env.race->route();
        TrafficRacer player = hovering_at(env, 0, 0);
        const std::unique_ptr<Traffic> t = env.make(3, player);
        Standstill moving, standing;
        float distance = 0;
        for (int s = 0; s < 60 * 300; ++s) {
            distance += 25 * kDt;
            if (distance > route.length()) distance = 0;
            player = hovering_at(env, distance, 25);
            t->step(kDt, {player}, kRunning);
            moving.look(*t);
        }
        for (const RoadJunction& j : env.network.junctions) {
            const RoadNode& node = env.network.section(j.section[1])->nodes[size_t(j.node[1])];
            player = hovering_at(env, node.route_distance, 0);
            for (int s = 0; s < 60 * 120; ++s) {
                t->step(kDt, {player}, kRunning);
                standing.look(*t);
            }
        }
        const std::string id = std::to_string(env.info.id);
        char text[128];
        std::snprintf(text, sizeof(text), ": longest stop %.1f s on the move, %.1f s at the junctions, jammed %.1f s",
                      moving.longest, standing.longest, standing.jam);
        check(moving.longest < 15 && standing.jam < 15, id + text);
    });
}

// The end node of a side street only marks a car for a new place (0x5834c0). With a slow player near it keeps its place
// and drives on.
NFSU_TEST_DATA(traffic_drives_past_street_ends) {
    PastStreetEnd past;
    each_track_with_junctions(game_dir, [&](const Env& env) {
        for (const RoadJunction& j : env.network.junctions) {
            const RoadNode& node = env.network.section(j.section[1])->nodes[size_t(j.node[1])];
            const TrafficRacer player = hovering_at(env, node.route_distance, 0);
            const std::unique_ptr<Traffic> t = env.make(3, player);
            std::vector<float> behind;
            for (int s = 0; s < 60 * 60; ++s) {
                t->step(kDt, {player}, kRunning);
                past.watch(*t, behind);
            }
        }
    });
    std::printf("     %d cars passed an end node, at most %.0f m further\n", past.cars, past.farthest);
    check(past.cars > 20, "cars reach the end nodes");
    check(past.farthest > 30, "they drive on behind them");
}

// The driver skill of the difficulty (0x59b620) is written to every driver, but no traffic rule of the original reads
// it.
NFSU_TEST_DATA(traffic_ignores_difficulty) {
    const auto traffic_after = [&](int difficulty) {
        RaceSetup setup;
        setup.track_id = 1102;
        setup.laps = 1;
        setup.autodrive = true;
        setup.traffic_level = 2;
        setup.difficulty = difficulty;
        RaceSimulation sim(game_dir, setup);
        for (int s = 0; s < 60 * 30; ++s) sim.update(RaceSimulation::kStep);
        std::vector<Vec3> out;
        out.reserve(sim.traffic()->size());
        for (size_t i = 0; i < sim.traffic()->size(); ++i) out.push_back(sim.traffic()->car(i).vehicle->position());
        return out;
    };
    const std::vector<Vec3> easy = traffic_after(0), hard = traffic_after(2);
    const bool same = std::equal(easy.begin(), easy.end(), hard.begin(), hard.end(),
                                 [](Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; });
    check(!easy.empty() && same, "the traffic drives the same on easy and on hard");
}
