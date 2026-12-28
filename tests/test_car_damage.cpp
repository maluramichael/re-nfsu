// The damage one sees in a drag race (scene/car_damage, docs/module-drag.md "Damage").
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "fx/car_effects.h"
#include "fx/particle_defs.h"
#include "fx/particle_system.h"
#include "game/race_simulation.h"
#include "scene/car_damage.h"
#include "scene/car_model.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

// A box of 4 x 2 m with the windscreen near the front, a tail light at the rear left and the left mirror.
BreakablePlaces small_car() {
    BreakablePlaces p;
    p.bounds_min = {-2, -1, 0};
    p.bounds_max = {2, 1, 1};
    p.parts[size_t(BreakablePart::WindowFront)] = Vec3{1.5f, 0.05f, 0.8f};
    p.parts[size_t(BreakablePart::BrakelightLeft)] = Vec3{-1.9f, 0.7f, 0.5f};
    p.parts[size_t(BreakablePart::MirrorLeft)] = Vec3{0.6f, 0.95f, 0.7f};
    return p;
}

constexpr float kFullHit = 100;  // more than 1 / 0.013

}  // namespace

NFSU_TEST(car_damage_sectors) {
    const CarDamage d(small_car());
    check(d.sector({2, 0.99f, 0}) == 1 && d.sector({2, -0.99f, 0}) == 8, "front from left to right");
    check(d.sector({1.9f, -1, 0}) == 9 && d.sector({-1.9f, -1, 0}) == 16, "right side to the rear");
    check(d.sector({-2, -0.99f, 0}) == 16 && d.sector({-2, 0.99f, 0}) == 23, "rear from right to left");
    check(d.sector({-1.9f, 1, 0}) == 24 && d.sector({1.9f, 1, 0}) == 31, "left side to the front");
    check(d.sector({50, 0.1f, 0}) == 4, "a point outside the box");
}

NFSU_TEST(car_damage_hits) {
    CarDamage d(small_car());
    d.hit({2, 0, 0}, kFullHit);
    check(d.show().empty() && d.shown() == DamageStages{}, "nothing shows before the car is totaled");
    d.total();
    const std::vector<BrokenPart> broken = d.show();
    check(broken.size() == 1 && broken[0].part == BreakablePart::WindowFront && broken[0].strength == 1.0f,
          "the hit at the front breaks the windscreen");
    check(d.shown().of(BreakablePart::WindowFront) == 3 && d.shown().of(BreakablePart::BrakelightLeft) == 0, "stages");
    check(d.show().empty(), "reported once");

    CarDamage weak(small_car());
    weak.total();
    for (int i = 0; i < 100; ++i) weak.hit({2, 0, 0}, 0.19f / 0.013f);
    check(weak.show().empty(), "a hit below 0.2 breaks nothing, however often");
    for (int i = 0; i < 100; ++i) weak.hit({2, 0, 0}, 0.04f / 0.013f);
    check(weak.show().empty(), "a hit below 0.05 leaves no trace");
}

NFSU_TEST(car_damage_option) {
    CarDamage d(small_car());
    d.set_enabled(false);
    d.hit({2, 0, 0}, kFullHit);
    d.total();
    d.set_enabled(true);
    check(d.show().empty(), "off: the hit left no trace");
    d.set_enabled(false);
    d.break_all();
    check(d.show().empty() && d.shown() == DamageStages{}, "off: a totaled car looks whole");
    d.set_enabled(true);
    check(d.show().size() == 3 && d.shown().lost(BreakablePart::MirrorLeft), "on: broken at once");
    d.set_enabled(false);
    check(d.show().empty() && d.shown() == DamageStages{}, "off again: whole at once");
}

NFSU_TEST(car_damage_repair) {
    CarDamage d(small_car());
    d.hit({2, 0, 0}, kFullHit);
    d.repair();
    d.total();
    check(d.show().empty(), "a car put back on the road is whole again");
    d.hit({2, 0, 0}, kFullHit);
    d.repair();
    check(d.show().size() == 1, "a totaled one stays broken");
}

NFSU_TEST_DATA(car_damage_parts_of_cars) {
    const CarCatalog catalog(game_dir);
    for (const char* car : {"RX7", "SKYLINE", "SUPRA"}) {
        const CarAssembly a = assemble_car(catalog, car);
        const auto has = [&](BreakablePart p) { return a.breakable.parts[size_t(p)].has_value(); };
        const bool markers = std::string(car) != "SUPRA";  // its solids have none for mirrors and windows
        check(has(BreakablePart::MirrorLeft) == markers && has(BreakablePart::WindowFront) == markers, car);
        check(has(BreakablePart::PlateRear) && has(BreakablePart::HeadlightLeft), "plate and light");
        size_t panes = 0;
        for (const CarPiece& p : a.pieces)
            for (const PaneLooks& pane : p.panes) {
                ++panes;
                check(p.looks.at(pane.group).texture == pane.stages[0].texture, "whole at the start");
                for (const GlassLook& g : pane.stages) check(catalog.has_texture(g.texture), "texture of the stage");
                check(pane.stages[0].texture != pane.stages[3].texture, "broken glass looks different");
            }
        check(panes > 0, "panes found");
    }
}

namespace {

// Full throttle in one lane until something stops the player. The simulation hands over the hits, both values of the
// option see the same race, only what stays on the car differs.
struct Crash {
    DragCar car;
    CarDamage on, off;
};

Crash crash_of(const std::string& game_dir, int track, uint32_t seed) {
    RaceSetup setup;
    setup.track_id = track;
    setup.mode = DriveMode::Drag;
    setup.traffic_level = 3;
    setup.seed = seed;
    RaceSimulation sim(game_dir, setup);
    const CarDamage whole(assemble_car(CarCatalog(game_dir), sim.racer(0).car).breakable);
    Crash crash{{}, whole, whole};
    crash.off.set_enabled(false);
    for (int step = 0; step < 60 * 40 && sim.drag()->car(0).status == 0; ++step) {
        const Vehicle& v = *sim.racer(0).vehicle;
        VehicleControls c;
        c.automatic = false;
        c.throttle = 1;
        c.shift = v.rpm() > 0.85f * v.info().engine.max_rpm ? 1 : 0;
        sim.set_player_controls(c);
        sim.update(RaceSimulation::kStep);
        for (const BodyHit& h : sim.take_hits(0)) {
            crash.on.hit(h.point, h.impulse);
            crash.off.hit(h.point, h.impulse);
        }
    }
    crash.car = sim.drag()->car(0);
    return crash;
}

}  // namespace

// Every light and window has emitters in the game files, and a stronger break throws more glass.
NFSU_TEST_DATA(car_damage_glass) {
    const auto defs = fx::load_particle_defs(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const auto shards = [&](const std::string& group, float strength) {
        fx::ParticleSystem system;
        system.set_viewers({Vec3{}});
        fx::CarEffects effects(defs, system);
        effects.break_glass(group, Mat4::identity(), {}, strength);
        return system.particle_count();
    };
    for (const char* group : {"CARFX_BREAK_WINDSHIELD", "CARFX_BREAK_WINDOW_LEFT_FRONT", "CARFX_BREAK_HEADLIGHT_LEFT",
                              "CARFX_BREAK_BRAKELIGHT_RIGHT"})
        check(shards(group, 1.0f) > shards(group, 0.1f), group);
    check(shards("CARFX_BREAK_NOTHING", 1.0f) == 0, "an unknown group throws nothing");
}

// The player ends at a wall in one race and in the traffic in the other. Which start value does the latter changes with
// every traffic rule, so the test looks for one.
NFSU_TEST_DATA(car_damage_in_a_race) {
    const Fpu24 fpu;
    Crash wall = crash_of(game_dir, 1201, 1);
    check(wall.car.status == kDragTotaled && !wall.car.hit_car, "totaled by a wall");
    wall.on.total();
    wall.off.total();
    check(wall.on.show().size() == 1, "on: a wall breaks what is near the hit");
    check(wall.off.show().empty() && wall.off.shown() == DamageStages{}, "off: the car looks whole");

    constexpr uint32_t kSeeds = 20;
    uint32_t seed = 1;
    const auto totaled_by_car = [&] {
        const DragCar car = crash_of(game_dir, 1206, seed).car;
        return car.status == kDragTotaled && car.hit_car;
    };
    while (seed <= kSeeds && !totaled_by_car()) ++seed;
    check(seed <= kSeeds, "totaled by a car (start value " + std::to_string(seed) + ")");
}
