// Street props: assets/street_props, physics/prop_body, physics/vehicle_props, game/street_props.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <utility>

#include "assets/street_props.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"
#include "game/street_props.h"
#include "physics/body_touch.h"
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
        check(d.knocked && d.resting && !d.stands_again && d.moved > 5 && d.highest > 0.1f && d.highest < 8 &&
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

namespace {

// A car or a prop that touches a standing bin, at 5 m/s along the normal and with some speed along the surface.
struct SlidingHit {
    const Street& street;
    StreetPropClass bin;
    Mat4 place;

    PropBody standing(float release_limit) const {
        StreetPropClass type = bin;
        type.release_limit = release_limit;
        return {type, street.props.find_shape(bin.key), place, street.collision};
    }

    static Vec3 velocity(Vec3 normal, float sliding) {
        return normal * -5.0f + normalize(cross({0, 0, 1}, normal)) * sliding;
    }

    // dt = 0: the point of the contact does not depend on the speed.
    bool car_breaks_it(const CarInfo& info, float sliding, float release_limit) const {
        PropBody prop = standing(release_limit);
        Vehicle v(info, street.collision);
        v.reset(prop.position(), 0);
        VehicleMotion m = v.motion();
        m.position = prop.position() - Vec3{info.hull->radius + prop.hull().radius + 1, 0, 0};
        const Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        const ConvexHull hull = info.hull->placed(axes, info.cg_offset * -1.0f);  // from the centre of mass
        BodyTouch touch;
        const HullLines corners_only;
        TouchBody self{hull, {m.forward, m.left, cross(m.forward, m.left)}, m.position, {}, corners_only};
        while (!find_touch(self, body_of(prop), 0, touch)) {
            if (self.position.x > prop.position().x) throw std::runtime_error("the car does not reach the bin");
            self.position.x += 0.02f;
        }
        m.position = self.position;
        m.velocity = velocity(touch.n, sliding);
        v.set_motion(m);
        check_touched(v.collide(prop, 0));
        return !prop.fixed();
    }

    bool prop_breaks_it(float sliding, float release_limit) const {
        PropBody prop = standing(release_limit), loose = standing(0);
        loose.set_position(prop.position() + Vec3{0.1f, 0, 0});
        BodyTouch touch;
        check_touched(find_touch(body_of(loose), body_of(prop), 0, touch));
        loose.apply_impulse({}, velocity(touch.n, sliding) * bin.mass);
        check_touched(loose.collide(prop, 0));
        return !prop.fixed();
    }

private:
    static TouchBody body_of(const PropBody& p) {
        return {p.hull(), {p.axis(0), p.axis(1), p.axis(2)}, p.position(), p.velocity(), p.edge_lines()};
    }
    static void check_touched(bool touched) {
        if (!touched) throw std::runtime_error("no contact with the bin");
    }
};

// The largest limit that a hit still breaks.
template <class Breaks>
float strength(Breaks breaks) {
    float low = 1e-4f, high = 1000;
    for (int i = 0; i < 40; ++i) {
        const float middle = (low + high) * 0.5f;
        (breaks(middle) ? low : high) = middle;
    }
    return low;
}

}  // namespace

// 0x46bea5 to 0x46beed: a prop is asked with the normal part of the impulse, friction comes after that (0x46bfe2).
NFSU_TEST_DATA(street_props_friction_breaks_nothing) {
    const Street street = load_street(game_dir, 1001);
    const StreetPropPlace& at = street.props.places[first_place(street.props, "ZCS_GarbageCanA")];
    const SlidingHit hit{street, *street.props.find_class(at.class_key), at.world};
    const CarInfo& info = car(game_dir);
    const auto by_car = [&](float sliding, float limit) { return hit.car_breaks_it(info, sliding, limit); };
    const auto by_prop = [&](float sliding, float limit) { return hit.prop_breaks_it(sliding, limit); };
    const auto compare = [](const std::string& who, const auto& breaks) {
        const float straight = strength([&](float limit) { return breaks(0.0f, limit); });
        const float sliding = strength([&](float limit) { return breaks(20.0f, limit); });
        check(straight > 0.01f && !breaks(20.0f, straight * 1.001f) && breaks(20.0f, straight * 0.999f),
              who + ": breaks a limit of " + std::to_string(straight) + " straight on, " + std::to_string(sliding) +
                  " when it slides along at 20 m/s");
    };
    compare("car", by_car);
    compare("loose bin", by_prop);
}

namespace {

// The class of this name from the first track that has it.
StreetPropClass class_named(const std::string& game_dir, const std::string& name) {
    for (const auto& e : std::filesystem::directory_iterator(path_join(game_dir, "Tracks"))) {
        if (e.path().filename().string().rfind("TRACKB", 0) != 0) continue;
        const StreetPropData data = load_street_props(ChunkFile::load(e.path().string()));
        for (const StreetPropClass& c : data.classes)
            if (c.name == name) return c;
    }
    throw std::runtime_error("no " + name);
}

// The largest limit that a normal impulse of 1 along x breaks at r from the centre of mass of this standing prop.
float limit_broken(StreetPropClass type, const Mat4& world, const TrackCollision& collision, Vec3 r) {
    return strength([&](float limit) {
        type.release_limit = limit;
        PropBody prop(type, nullptr, world, collision);
        static_cast<void>(prop.hold_or_release(r, {1, 0, 0}));
        return !prop.fixed();
    });
}

}  // namespace

// 0x597980: the arm is r plus the centre of mass of the class, so of an upright sign it starts at the foot.
NFSU_TEST_DATA(street_props_arm_from_the_foot) {
    const Street street = load_street(game_dir, 1001);
    const StreetPropClass sign = class_named(game_dir, "CS_STREETSIGN_B");
    for (const float height : {2.0f, 3.0f}) {
        const float limit =
            limit_broken(sign, Mat4::identity(), street.collision, Vec3{0, 0, height} - sign.centre_of_mass);
        check(std::fabs(limit - height) < 0.001f,
              "hit " + std::to_string(height) + " m above the foot breaks a limit of " + std::to_string(limit));
    }
}

// 0x597a89: the foot takes as much as the hit gives, so a prop that breaks off turns but does not fly away by that
// part.
NFSU_TEST_DATA(street_props_foot_pushes_back) {
    const Street street = load_street(game_dir, 1001);
    const StreetPropClass sign = class_named(game_dir, "CS_STREETSIGN_B");
    PropBody prop(sign, nullptr, Mat4::identity(), street.collision);
    const Vec3 r{0, 0, -1.7f}, hit{10, 0, 0};
    const float share = prop.hold_or_release(r, hit);
    prop.apply_impulse(r, hit * share);
    const float spin =
        sign.release_limit / hit.x * dot(cross(r + sign.centre_of_mass, hit), {0, 1, 0}) / sign.inertia[1][1];
    const Vec3 v = prop.velocity();
    check(std::fabs(share - sign.release_limit / hit.x) < 1e-6f && dot(v, v) < 1e-6f &&
              std::fabs(prop.spin().y / spin - 1) < 0.001f,
          "speed " + std::to_string(std::sqrt(dot(v, v))) + " m/s, spin " + std::to_string(prop.spin().y) +
              ", expected " + std::to_string(spin));
}

// 0x46ba50: the inertia in the size of an impulse is not turned with the prop.
NFSU_TEST_DATA(street_props_impulse_inertia_not_turned) {
    const Street street = load_street(game_dir, 1001);
    const StreetPropClass gate = class_named(game_dir, "ZCS_ParkgateA");
    Mat4 quarter = Mat4::identity();
    quarter.m[0][0] = 0, quarter.m[0][1] = 1, quarter.m[1][0] = -1, quarter.m[1][1] = 0;
    const auto term = [&](const Mat4& world, Vec3 n) {
        return PropBody(gate, nullptr, world, street.collision).impulse_term({0, 0, 1}, n);
    };
    const float straight = term(Mat4::identity(), {1, 0, 0}), turned = term(quarter, {1, 0, 0});
    check(std::fabs(turned - straight) < 1e-3f && std::fabs(term(quarter, {0, 1, 0}) - straight) > 0.1f,
          "along x " + std::to_string(straight) + ", after a quarter turn " + std::to_string(turned));
}

// The oddity of the original: the centre of mass of the class is not turned with the prop (0x5979bd).
NFSU_TEST_DATA(street_props_arm_not_turned) {
    const Street street = load_street(game_dir, 1001);
    const StreetPropClass gate = class_named(game_dir, "ZCS_ParkgateA");
    Mat4 quarter = Mat4::identity();  // a quarter turn about the vertical
    quarter.m[0][0] = 0, quarter.m[0][1] = 1, quarter.m[1][0] = -1, quarter.m[1][1] = 0;
    const Vec3 c = gate.centre_of_mass;
    const float unturned = std::max(1.0f, std::hypot(c.y, c.z));
    const float turned = std::max(1.0f, std::hypot(c.x, c.z));
    const float limit = limit_broken(gate, quarter, street.collision, {});
    check(std::fabs(unturned - turned) > 0.1f && std::fabs(limit - unturned) < 0.001f,
          "breaks a limit of " + std::to_string(limit) + ", unturned " + std::to_string(unturned) + ", turned " +
              std::to_string(turned));
}

namespace {

// How far the corners of a prop are behind the walls and under the road it stands before.
struct Sunk {
    float wall = 0, road = 0;
};

Sunk sunk(const PropBody& body, const TrackCollision& collision) {
    Sunk out;
    for (const Vec3& p : body.hull().points) {
        const Vec3 corner = body.position() + body.axis(0) * p.x + body.axis(1) * p.y + body.axis(2) * p.z;
        SegmentHit hit;
        if (collision.sweep(body.position(), corner, polygon_kind::Wall, hit) &&
            dot(hit.normal, corner - hit.point) < 0)
            out.wall = std::max(out.wall, -dot(hit.normal, corner - hit.point));
        if (collision.sweep(body.position(), corner, polygon_kind::Ground, hit))
            out.road = std::max(out.road, -dot(hit.normal, corner - hit.point));
    }
    return out;
}

}  // namespace

// Every prop of six tracks thrown from its place: it comes to rest with no corner left in the road or in a wall.
// A few flat signs rock on the spot for longer. The machine code of the original does that with 19 of the 1240 throws.
NFSU_TEST_DATA(street_props_whole_hull) {
    int thrown = 0, resting = 0, rocking = 0, lost = 0, stuck = 0;
    for (const int track : {1001, 1003, 1102, 1105, 1201, 1301}) {
        const Street street = load_street(game_dir, track);
        for (size_t i = 0; i < street.props.places.size(); ++i) {
            const StreetPropPlace& at = street.props.places[i];
            const StreetPropClass* type = street.props.find_class(at.class_key);
            if (!type) continue;
            PropBody body(*type, street.props.find_shape(type->key), at.world, street.collision);
            const float angle = float(i % 8) * 0.785398f;
            body.apply_impulse({0, 0, 0.1f}, Vec3{std::cos(angle), std::sin(angle), 0.2f} * (15 * type->mass));
            for (int s = 0; s < 60 * 20 && !body.lost() && body.state() != PropState::Resting; ++s)
                body.step(kStep, street.collision);
            ++thrown;
            lost += body.lost();
            const Vec3 v = body.velocity(), w = body.spin();
            if (body.state() != PropState::Resting) {
                rocking += dot(v, v) < 2 * 2 && dot(w, w) < 10 * 10;
                continue;
            }
            ++resting;
            const Sunk s = sunk(body, street.collision);
            stuck += s.wall > 0.1f || s.road > 0.1f;
        }
    }
    char text[160];
    std::snprintf(text, sizeof(text),
                  "%d thrown, %d at rest, %d rock on the spot, %d lost, %d with a corner over 0.1 m in a wall or road",
                  thrown, resting, rocking, lost, stuck);
    check(thrown > 1000 && resting + rocking == thrown && rocking * 50 < thrown && lost == 0 && stuck * 200 < thrown,
          text);
}

namespace {

// Seconds until a prop that was hit at this place counts as lost, -1 if it does not within the given time.
float lost_after(const Street& street, Vec3 at, int seconds) {
    const StreetPropClass& type = *street.props.find_class(street.props.places[0].class_key);
    Mat4 world = Mat4::identity();
    world.m[3][0] = at.x;
    world.m[3][1] = at.y;
    world.m[3][2] = at.z;
    PropBody body(type, street.props.find_shape(type.key), world, street.collision);
    body.apply_impulse({}, {0, 0, -0.001f});
    for (int i = 0; i < seconds * 60; ++i) {
        body.step(kStep, street.collision);
        if (body.lost()) return float(i) * kStep;
    }
    return -1;
}

}  // namespace

// 0x595750: lost is what lies under a road, not what has no road below it.
NFSU_TEST_DATA(street_props_out_of_the_world) {
    const Street street = load_street(game_dir, 1001);
    const Mat4& on_road = street.props.places[0].world;
    const float under = lost_after(street, {on_road.m[3][0], on_road.m[3][1], on_road.m[3][2] - 10}, 1);
    check(under == 0, "10 m under the road: lost after " + std::to_string(under) + " s");
    const Vec3 beside = street.collision.data().bounds_max() + Vec3{500, 500, 0};
    float road = 0;
    check(!street.collision.ground_height_at(beside.x, beside.y, road), "no road beside the map");
    const float fall = lost_after(street, beside, 10);
    check(fall > 3 && fall < 6, "beside the map: falls 100 m, lost after " + std::to_string(fall) + " s");
}

namespace {

// A bin that comes loose at once and a second one 4 m further along way, which holds like a post up to second_limit.
StreetPropData two_bins(const Street& street, Vec3 way, float second_limit) {
    StreetPropData two = only(street.props, first_place(street.props, "ZCS_GarbageCanA"));
    for (StreetPropClass& c : two.classes) c.release_limit = 0;
    const Vec3 gap = way * 4;
    StreetPropPlace second = two.places[0];
    second.box_min = second.box_min + gap;
    second.box_max = second.box_max + gap;
    second.world.m[3][0] += gap.x;
    second.world.m[3][1] += gap.y;
    if (second_limit > 0) {
        StreetPropClass post = *two.find_class(second.class_key);
        CollisionShape shape = *two.find_shape(post.key);
        shape.key = second.class_key = post.key = 1;
        post.release_limit = second_limit;
        two.classes.push_back(post);
        two.shapes.push_back(shape);
    }
    two.places.push_back(second);
    return two;
}

struct Pushed {
    int down = 0;
    float furthest = 0;  // m the first bin came along way
};

Pushed push_first(const std::string& game_dir, const Street& street, StreetPropData bins, Vec3 way) {
    StreetProps props(std::move(bins), street.collision, StreetPropsMode::Original);
    const Vec3 middle = (props.place(0).box_min + props.place(0).box_max) * 0.5f;
    Vehicle v(car(game_dir), street.collision);
    v.reset(middle - way * 4, std::atan2(way.y, way.x));
    VehicleMotion m = v.motion();
    m.velocity = way * 20.0f;
    v.set_motion(m);
    Pushed out;
    for (int i = 0; i < 60 * 8; ++i) {
        // the car is gone after the first hit, so that only the first bin can reach the second
        if (props.knocked_over() == 0) v.step({}, kStep), props.collide(v, kStep);
        props.step(kStep, {middle});
        if (const PropBody* first = props.body(0))
            out.furthest = std::max(out.furthest, dot(first->position() - middle, way));
    }
    out.down = props.knocked_over();
    return out;
}

}  // namespace

// 0x469580: a loose prop wakes the ones it reaches and pushes them.
NFSU_TEST_DATA(street_props_hit_each_other) {
    const Street street = load_street(game_dir, 1001);
    const StreetPropPlace& at = street.props.places[first_place(street.props, "ZCS_GarbageCanA")];
    const Vec3 way = free_way(street.collision, (at.box_min + at.box_max) * 0.5f);
    const Pushed loose = push_first(game_dir, street, two_bins(street, way, 0), way);
    check(loose.down == 2, "the bin takes the second one with it: " + std::to_string(loose.down) + " knocked over");
    const Pushed post = push_first(game_dir, street, two_bins(street, way, 1000), way);
    check(post.down == 1 && post.furthest < loose.furthest * 0.8f,
          "a post holds and slows the bin: " + std::to_string(post.furthest) + " m instead of " +
              std::to_string(loose.furthest) + " m");
}

// 0x597390: 0.01 * v * v against the motion, so the fall ends at sqrt(m * 9.8 / 0.01).
NFSU_TEST_DATA(street_props_air_drag) {
    const Street street = load_street(game_dir, 1001);
    StreetPropClass type = *street.props.find_class(street.props.places[0].class_key);
    type.mass = 0.02f;
    Mat4 high = street.props.places[0].world;
    high.m[3][2] += 300;
    for (const bool drag : {false, true}) {
        PropBody body(type, nullptr, high, street.collision);
        body.set_drag(drag);
        body.apply_impulse({}, {0, 0, -0.001f});
        for (int i = 0; i < 60 * 4; ++i) body.step(kStep, street.collision);
        const float speed = -body.velocity().z, expected = drag ? std::sqrt(0.02f * 9.8f / 0.01f) : 39.2f;
        check(std::fabs(speed - expected) < 0.05f * expected, std::string(drag ? "with" : "without") +
                                                                  " drag: " + std::to_string(speed) +
                                                                  " m/s, expected " + std::to_string(expected));
    }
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
