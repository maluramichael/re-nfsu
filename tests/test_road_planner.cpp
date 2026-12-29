// The autopilot's driver on the road (engine/autopilot/road_planner) at places where he once got stuck.
#include <cmath>
#include <cstdio>
#include <string>

#include "check.h"
#include "fpu24.h"
#include "game/race_simulation.h"
#include "pilot_drive.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

float distance(Vec3 a, Vec3 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// Track 1004 in reverse: a reset zone puts every car that gets into it at kInZone onto the road node kNode. The node
// faces the zone, one metre in front of it.
constexpr Vec3 kInZone{1611.0f, 222.0f, 59.0f};
constexpr Vec3 kNode{1615.0f, 229.0f, 59.0f};
constexpr float kPassing = 30.0f;  // m from the node, where the test takes the car
constexpr float kAway = 50.0f;     // m along the route from the node: the place is behind the car

// Seconds the driver needs from the node until he is kAway from it, rolling at `speed` m/s when he starts there. -1 if
// he does not get away.
double seconds_to_leave(const std::string& game_dir, float speed) {
    RaceSetup setup;
    setup.track_id = 1004;
    setup.reverse = true;
    setup.player_car = "GOLF";
    setup.opponent_cars = {"GOLF"};  // alone on the track the driver tries more plans
    setup.traffic_cars = false;
    setup.over_car = kAutopilotCar;
    RaceSimulation sim(game_dir, setup);
    enum class Step { Driving, InZone, OnNode, Away } step = Step::Driving;
    double since = 0;
    float from = 0;
    double needed = -1;
    constexpr double kLimit = 60;  // s, he passes the place after about 30 s
    test::drive_with_pilot(sim, false, kLimit, 0, [&](const RaceSimulation& s) {
        Vehicle& car = *s.racer(0).vehicle;
        const RacerStatus& me = s.race().racer(0);
        const float along = me.progress * s.race().route().length();
        if (step == Step::Driving && distance(car.position(), kNode) < kPassing) {
            car.reset(kInZone, 0);
            step = Step::InZone;
        } else if (step == Step::InZone && distance(car.position(), kNode) < 1.0f) {
            if (speed > 0) car.glide(car.position(), std::atan2(car.forward().y, car.forward().x), speed, true);
            since = s.race().race_time();
            from = along;
            step = Step::OnNode;
        } else if (step == Step::OnNode && along - from > kAway) {
            needed = s.race().race_time() - since;
            step = Step::Away;
        }
    });
    check(step != Step::Driving && step != Step::InZone, "the zone puts the car onto the node");
    return needed;
}

}  // namespace

NFSU_TEST_DATA(road_planner_leaves_reset_node_1004) {
    const Fpu24 fpu;
    for (const float speed : {0.0f, 4.0f, 8.0f}) {
        const double needed = seconds_to_leave(game_dir, speed);
        char text[96];
        std::snprintf(text, sizeof text, "from %.0f m/s away from the node after %.1f s", speed, needed);
        std::printf("     %s\n", text);
        check(needed >= 0 && needed < 10.0, text);
    }
}
