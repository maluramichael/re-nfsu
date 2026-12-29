// Traffic cars at the train of 14th and Vine Construction (docs/module-train.md, "Traffic cars"): they do not see it
// and are hit by it.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/race_simulation.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = RaceSimulation::kStep;
constexpr int kTrack = 1201;
constexpr bool kRunning = true;      // the race has started
constexpr float kPlayer = 1640;      // m along the route, less than 50 m before the train: it starts at once
constexpr int kSeconds = 9;          // the last car of the train is across by then
constexpr int kRoad = 9;             // section that leads over the rails, about 12 m between its nodes
constexpr int kCrossingNode = 28;    // the node next to the rails
constexpr float kCarSpeed = 20;      // m/s
constexpr float kInsideAlong = 6;    // m from the middle of a part, no contact pushes a car so deep
constexpr float kInsideBeside = 1;   // m
constexpr float kCrashImpulse = 30;  // 0x6b72bc

Vec3 row(const Mat4& m, int i) {
    return {m.m[i][0], m.m[i][1], m.m[i][2]};
}

bool inside(const Train& train, Vec3 p) {
    for (const Train::Part& part : train.parts()) {
        const Vec3 way = p - row(part.frame, 3);
        if (std::fabs(dot(way, row(part.frame, 1))) < kInsideAlong &&
            std::fabs(dot(way, row(part.frame, 0))) < kInsideBeside)
            return true;
    }
    return false;
}

struct Meeting {
    bool inside = false;
    float impulse = 0;
    bool physics = false;  // drives with its physics at the end
};

// A track with its train, and one traffic car on the road over the rails.
class Crossing {
public:
    explicit Crossing(const std::string& game_dir) : sim_(game_dir, setup()) {
        const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
        info_ = *find_track(load_track_infos(globalb), kTrack);
        cars_ = load_car_infos(globalb);
        const RouteSample at = sim_.race().route().at(kPlayer);
        sim_.racer(0).vehicle->glide(at.point, std::atan2(at.tangent.y, at.tangent.x), 1);
    }

    Meeting drive(int nodes_away, int side) const {
        const Route& route = sim_.race().route();
        const Traffic& source = *sim_.traffic();
        TrafficSetup setup;
        setup.level = 1;
        Traffic traffic(source.network(), {}, info_, route, sim_.collision(), source.kinds(), cars_, setup, {});
        const RoadSection& road = *source.network().section(kRoad);
        int lane = 0;
        while (!road.has_lane(side, lane)) ++lane;
        traffic.put(0, kRoad, kCrossingNode + (side == 0 ? -nodes_away : nodes_away), side, lane, kCarSpeed);
        TrafficRacer player;  // far above: near enough that the car keeps its place, and no obstacle
        player.position = {0, 0, 5000};
        player.route_distance = kPlayer;
        Train train = *sim_.train();
        train.watch(*sim_.racer(0).vehicle);
        Meeting out;
        for (int i = 0; i < 60 * kSeconds; ++i) {
            traffic.step(kDt, {player}, kRunning);
            train.step(kDt);
            out.impulse = (std::max)(out.impulse, traffic.collide(train));
            out.inside = out.inside || inside(train, traffic.car(0).vehicle->position());
        }
        out.physics = traffic.car(0).state == TrafficState::Hit;
        return out;
    }

private:
    static RaceSetup setup() {
        RaceSetup s;
        s.track_id = kTrack;
        s.laps = 1;
        s.mode = DriveMode::Drag;
        s.traffic_level = 1;
        return s;
    }

    RaceSimulation sim_;
    TrackInfo info_;
    std::vector<CarInfo> cars_;
};

}  // namespace

NFSU_TEST_DATA(train_hits_traffic) {
    const Fpu24 fpu;
    const Crossing crossing(game_dir);
    int hits = 0, crashes = 0, through = 0, missed = 0;
    for (int side = 0; side < 2; ++side)
        for (int nodes = 1; nodes <= 16; ++nodes) {
            const Meeting m = crossing.drive(nodes, side);
            std::printf("     side %d, %2d nodes away: impulse %.0f%s\n", side, nodes, m.impulse,
                        m.inside ? ", inside the train" : "");
            hits += m.impulse > 0, crashes += m.impulse >= kCrashImpulse, through += m.inside;
            missed += m.physics != (m.impulse > 0);
        }
    check(through == 0, std::to_string(through) + " of 32 cars drive through the train");
    check(hits >= 8 && hits < 32, std::to_string(hits) + " are hit, the others are past before or come after it");
    check(crashes > 0, std::to_string(crashes) + " of them so hard that it is a crash");
    check(missed == 0, "exactly the cars that are hit get their physics");
}
