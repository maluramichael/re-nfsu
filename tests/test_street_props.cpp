// Street props: assets/street_props, physics/prop_body, physics/vehicle_props, game/street_props.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#include "assets/street_props.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"
#include "game/street_props.h"
#include "physics/car_info.h"
#include "physics/convex_hull.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kStep = 1.0f / 60.0f;

const CarInfo& car(const std::string& game_dir) {
    static std::vector<CarInfo> loaded;
    if (loaded.empty()) loaded = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    for (CarInfo& c : loaded)
        if (c.name == "RX7") {
            if (!c.hull) load_car_hull(c, game_dir);
            return c;
        }
    throw std::runtime_error("RX7 missing");
}

struct Street {
    TrackCollision collision;
    StreetPropData props;
};

Street load_street(const std::string& game_dir, int track) {
    const ChunkFile file = ChunkFile::load(game_dir + "/Tracks/TRACKB" + std::to_string(track) + ".lzc");
    return {TrackCollision::load(file), load_street_props(file)};
}

// One prop of the class alone on its street, so that the others do not mix in.
StreetPropData only(const StreetPropData& all, size_t place) {
    StreetPropData one = all;
    one.places = {all.places.at(place)};
    return one;
}

struct Drive {
    float moved = 0, highest = 0, rest_after = 0, speed_loss = 0;
    bool knocked = false, resting = false, stands_again = false;
    Mat4 end;
};

struct Approach {
    size_t place = 0;
    float speed = 0;  // m/s
    StreetPropsMode mode = StreetPropsMode::Original;
    double seconds = 0;
};

// The open side of a prop: a direction in which no wall is near.
Vec3 free_way(const TrackCollision& collision, Vec3 middle) {
    const Vec3 up = middle + Vec3{0, 0, 0.5f};
    for (const Vec3 d : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}}) {
        SegmentHit hit;
        if (!collision.sweep(up - d * 8, up + d * 8, polygon_kind::Solid, hit)) return d;
    }
    return {1, 0, 0};
}

// The car comes towards the prop, rolls on for a second and stays there.
Drive drive_into(const std::string& game_dir, const Street& street, const Approach& approach) {
    const float speed = approach.speed;
    StreetProps props(only(street.props, approach.place), street.collision, approach.mode);
    const StreetPropPlace& at = props.place(0);
    const Vec3 middle = (at.box_min + at.box_max) * 0.5f;
    Vehicle v(car(game_dir), street.collision);
    const Vec3 way = free_way(street.collision, middle);
    v.reset(middle - way * 6, std::atan2(way.y, way.x));
    VehicleMotion m = v.motion();
    m.velocity = way * speed;
    for (float& w : m.wheel_speed) w = speed / 0.32f;
    v.set_motion(m);
    Drive out;
    const Vec3 start = {at.world.m[3][0], at.world.m[3][1], at.world.m[3][2]};
    for (int i = 0; i < int(approach.seconds * 60); ++i) {
        const bool rolling = float(i) * kStep < 1.0f;
        if (rolling) {
            v.step({}, kStep);
            const float before = v.speed();
            props.collide(v, kStep);
            out.speed_loss = std::max(out.speed_loss, before - v.speed());
        }
        props.step(kStep, {v.position()});
        const std::vector<StreetPropPose> poses = props.poses();
        if (poses.empty()) {
            out.stands_again = out.knocked;
            continue;
        }
        out.knocked = true;
        out.stands_again = false;
        const PropBody* body = props.body(0);
        if (!body) continue;
        out.end = poses[0].world;
        const Vec3 now = {out.end.m[3][0], out.end.m[3][1], out.end.m[3][2]};
        const Vec3 d = now - start;
        out.moved = std::sqrt(d.x * d.x + d.y * d.y);
        out.highest = std::max(out.highest, d.z);
        if (body->state() == PropState::Resting && !out.resting) out.resting = true, out.rest_after = float(i) * kStep;
    }
    return out;
}

size_t first_place(const StreetPropData& data, const std::string& name) {
    for (size_t i = 0; i < data.places.size(); ++i)
        if (const StreetPropClass* c = data.find_class(data.places[i].class_key); c && c->name == name) return i;
    throw std::runtime_error("no " + name);
}

}  // namespace

NFSU_TEST_DATA(street_props_tables_all_tracks) {
    int tracks = 0, without_class = 0, without_shape = 0, places = 0, broken = 0;
    for (const auto& e : std::filesystem::directory_iterator(path_join(game_dir, "Tracks"))) {
        const std::string name = e.path().filename().string();
        if (name.rfind("TRACKB", 0) != 0) continue;
        const StreetPropData d = load_street_props(ChunkFile::load(e.path().string()));
        ++tracks;
        for (const StreetPropPlace& p : d.places) {
            ++places;
            const StreetPropClass* c = d.find_class(p.class_key);
            if (!c) {
                ++without_class;
                continue;
            }
            without_shape += d.find_shape(c->key) == nullptr;
            const Vec3 at{p.world.m[3][0], p.world.m[3][1], p.world.m[3][2]};
            const Vec3 size = p.box_max - p.box_min;
            const bool class_ok = c->friction >= 0 && c->friction <= 1 && c->restitution >= 0 && c->restitution < 1;
            const bool place_ok = dot(at, at) < 1e8f && p.section > 0 && p.placement >= 0 && size.x >= 0 && size.y >= 0;
            if (!class_ok || !place_ok) ++broken;
        }
    }
    check(tracks > 20 && places > 3000 && broken == 0, std::to_string(tracks) + " tracks, " + std::to_string(places) +
                                                           " places, " + std::to_string(broken) + " broken");
    check(without_class == 51, "places without a class, never drawn: " + std::to_string(without_class));
    check(without_shape == 0, "classes in use without a collision shape: " + std::to_string(without_shape));
}

NFSU_TEST_DATA(street_props_knock_over) {
    const Street street = load_street(game_dir, 1001);
    for (const char* name : {"CS_STREETSIGN_B", "ZCS_SignNoParkingA", "ZCS_GarbageCanA", "ZCS_OilBarrel"}) {
        const size_t place = first_place(street.props, name);
        const Drive d = drive_into(game_dir, street, {place, 30, StreetPropsMode::Original, 12});
        char text[160];
        std::snprintf(text, sizeof(text), "%s: moved %.1f m, up to %.1f m, rest after %.1f s, car lost %.2f m/s", name,
                      d.moved, d.highest, d.rest_after, d.speed_loss);
        check(d.knocked && d.resting && !d.stands_again && d.moved > 5 && d.highest > 0.1f && d.highest < 20 &&
                  d.speed_loss < 12,
              text);
        const Drive back = drive_into(game_dir, street, {place, 30, StreetPropsMode::ComeBack, 14});
        check(back.knocked && back.stands_again, std::string(name) + ": stands again with the option");
    }
    const Drive off = drive_into(game_dir, street, {0, 30, StreetPropsMode::Off, 2});
    check(!off.knocked && off.speed_loss == 0, "switched off nothing moves");
}

// 0x597980: below the limit of its class the prop holds like a post.
NFSU_TEST_DATA(street_props_post_holds) {
    Street street = load_street(game_dir, 1001);
    const size_t place = first_place(street.props, "CS_STREETSIGN_B");
    for (StreetPropClass& c : street.props.classes) c.release_limit = 1000;
    const Drive d = drive_into(game_dir, street, {place, 10, StreetPropsMode::Original, 3});
    check(!d.knocked && d.speed_loss > 5, "the car stops at the post, lost " + std::to_string(d.speed_loss) + " m/s");
}

NFSU_TEST_DATA(street_props_in_a_race) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    size_t most = 0;
    int first = -1;
    size_t hits = 0, players = 0, moving = 0;
    for (int i = 0; i < 60 * 120; ++i) {
        sim.update(kStep);
        most = std::max(most, sim.street_props().body_count());
        for (const PropHit& hit : sim.take_prop_hits()) {
            ++hits;
            players += hit.car == 0;
            moving += hit.speed > 1 && hit.smack_type != 0;
        }
        if (first < 0 && sim.street_props().knocked_over() > 0) first = i;
    }
    check(sim.street_props().knocked_over() > 0 && most <= StreetProps::kMaxBodies,
          std::to_string(sim.street_props().knocked_over()) + " knocked over in 120 s, the first after " +
              std::to_string(first / 60) + " s, at most " + std::to_string(most) + " awake");
    check(players > 0 && moving > 0 && moving <= hits,
          "hits for the sound: " + std::to_string(hits) + ", " + std::to_string(players) + " of the player");
}
