// Diagnose (vorläufig)
#include <cmath>
#include <cstdio>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "physics/car_info.h"
#include "physics/vehicle.h"

using namespace nfsu;
using namespace nfsu::test;

NFSU_TEST(dynamics_diag) {
    const std::vector<CarInfo> cars = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const CarInfo& rx7 = find_car_info(cars, "RX7");
    FlatGround ground;
    for (int side = 0; side < 2; ++side) {
        Vehicle v(rx7, ground);
        VehicleControls c;
        c.throttle = 1;
        for (int i = 0; i < 600 && v.forward_speed() < 16.7f; ++i) v.step(c, 1.0f / 60);
        c.steer = side == 0 ? 0.6f : -0.6f;
        for (int i = 0; i < 600; ++i) {
            const float e = 16.7f - v.forward_speed();
            c.throttle = e > 0 ? std::fmin(1.0f, e * 0.5f) : 0.0f;
            c.brake = e < -2 ? 0.3f : 0.0f;
            v.step(c, 1.0f / 60);
            if (i % 30 == 0) {
                std::printf("%s t %.1f v %.2f yaw %.3f slip %.3f gear %d rpm %.0f st %.1f | ", side ? "R" : "L", i / 60.0f,
                            v.forward_speed(), v.yaw_rate(), v.slip_angle(), v.gear(), v.rpm(), v.steer_angle() * 57.3f);
                for (int k = 0; k < 4; ++k)
                    std::printf("[%d L%.2f x%.3f fy%.2f fx%.2f a%.2f g%.2f%s] ", k, v.wheel(k).load, v.wheel(k).compression,
                                v.wheel(k).force_y, v.wheel(k).force_x, v.wheel(k).slip_angle, v.wheel(k).grip_scale,
                                v.wheel(k).sliding ? "S" : "");
                std::printf("\n");
            }
        }
    }
    check(true, "diag");
}

#include "game/race_simulation.h"
NFSU_TEST(dynamics_diag_sprint) {
    RaceSetup setup;
    setup.track_id = 1102;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    double t = 0;
    double next = 92.1;
    while (t < 96) {
        sim.update(RaceSimulation::kStep);
        t += RaceSimulation::kStep;
        for (const RaceEvent& e : sim.take_events())
            if (e.type == RaceEventType::Reset && e.racer == 0)
                std::printf("RESET t %.1f -> (%.1f %.1f %.1f)\n", t, e.pose.position.x, e.pose.position.y, e.pose.position.z);
        if (t >= next) {
            next += 0.2;
            const Vehicle& v = *sim.racer(0).vehicle;
            std::printf("t %.1f p (%.1f %.1f %.2f) v %.1f up (%.2f %.2f %.2f) gear %d rpm %.0f on %d |", t, v.position().x,
                        v.position().y, v.position().z, v.forward_speed(), v.up().x, v.up().y, v.up().z, v.gear(), v.rpm(),
                        v.wheels_on_ground());
            std::printf(" hd %.3f st %.1f slip %.3f yaw %.2f walls %d", v.heading(), v.steer_angle() * 57.3f, v.slip_angle(), v.yaw_rate(), sim.wall_contacts());
            std::printf("\n");
        }
    }
    check(true, "diag");
}
