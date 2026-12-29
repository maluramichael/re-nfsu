// The race camera on real drives (physics, collision, the AI at the wheel): it stays calm next to the car and the jump
// camera only comes where the original allows it.
#include <cmath>
#include <cstdio>
#include <string>

#include "check.h"
#include "game/race_simulation.h"
#include "scene/chase_camera.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

// Jerk of the eye relative to the car: second difference from frame to frame, m.
class Jerk {
public:
    void cut() { frames_ = 0; }
    void add(Vec3 eye, Vec3 car) {
        const Vec3 now = eye - car;
        const Vec3 d = now - last_ * 2.0f + before_;
        before_ = last_;
        last_ = now;
        // The mover averages the acceleration over four frames after a cut.
        if (++frames_ > 3) worst_ = std::fmax(worst_, std::sqrt(dot(d, d)));
    }
    float worst() const { return worst_; }

private:
    Vec3 last_, before_;
    int frames_ = 0;
    float worst_ = 0;
};

struct Ride {
    float jerk = 0;          // m per frame
    float jerk_no_wall = 0;  // the same without the check against walls
    int jumps = 0, in_the_air = 0;
};

Ride ride(const std::string& game_dir, int track, double seconds) {
    RaceSetup setup;
    setup.track_id = track;
    setup.laps = 1;
    setup.autodrive = true;
    setup.street_props = StreetPropsMode::Off;  // the limits below belong to this very drive
    setup.opponent_cars.clear();                // alone: a push of an opponent would change it
    RaceSimulation sim(game_dir, setup);
    const Vehicle& player = *sim.racer(0).vehicle;
    ChaseCamera camera(player.info()), no_wall(player.info());
    camera.set_ground(&sim.collision());
    camera.set_jump_road([&](Vec3 position, float speed) {
        if (jump_camera_blocked(track, position)) return std::vector<RoadStep>{};
        return road_preview(sim.roads(), sim.race().route(), {player.performance_class(), position, speed});
    });
    Jerk with_wall, without_wall;
    Ride out;
    const float dt = RaceSimulation::kStep;
    bool jump = false;
    for (double t = 0; t < seconds && sim.race().state() != RaceState::Finished; t += dt) {
        sim.update(dt);
        for (const RaceEvent& e : sim.take_events()) {
            if (e.type != RaceEventType::Reset || e.racer != 0) continue;
            for (ChaseCamera* c : {&camera, &no_wall}) c->cut();
            with_wall.cut();
            without_wall.cut();
        }
        ChaseTarget car = chase_target_of(player);
        car.route_distance = sim.race().racer(0).sample.distance;
        camera.update(car, dt);
        no_wall.update(car, dt);
        if (camera.special_mode() != 0 && !jump) ++out.jumps;
        if (car.wheels_on_ground == 0) ++out.in_the_air;
        // The jump camera stands still beside the road: only the chase camera has to keep to the car.
        jump = camera.special_mode() != 0;
        if (jump) with_wall.cut();
        with_wall.add(camera.eye(), car.position);
        without_wall.add(no_wall.eye(), car.position);
    }
    out.jerk = with_wall.worst();
    out.jerk_no_wall = without_wall.worst();
    std::printf("     %d: %d frames in the air, %d jump cameras, jerk %.4f m, without walls %.4f m\n", track,
                out.in_the_air, out.jumps, out.jerk, out.jerk_no_wall);
    return out;
}

// When the car squeezes along a wall, the check of the original (0x4838e0) pushes the eye away as soon as the edge of
// the wall comes near. On 1001 that happens at about 10 m/s, 70 s into the race.
void check_calm(const Ride& r) {
    check(r.jerk_no_wall < 0.05f, "the way of the eye itself is smooth");
    check(r.jerk < 0.25f, "a wall moves the eye by less than 25 cm per frame");
}

}  // namespace

NFSU_TEST_DATA(camera_race_sim_1001) {
    const Ride r = ride(game_dir, 1001, 150.0);
    check_calm(r);
    check(r.jumps == 0, "no jump camera: the only jump is where the original leaves it out (0x42c4b0)");
}

NFSU_TEST_DATA(camera_race_sim_1007) {
    check_calm(ride(game_dir, 1007, 80.0));
}
