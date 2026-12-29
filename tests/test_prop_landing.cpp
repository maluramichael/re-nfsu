// A street prop on the road: physics/hull_gap, physics/prop_ground.
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/street_props.h"
#include "check.h"
#include "physics/hull_gap.h"
#include "physics/prop_body.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kStep = 1.0f / 60.0f;

std::vector<Vec3> box_at(Vec3 middle, float half) {
    return ConvexHull::box(middle - Vec3{half, half, half}, middle + Vec3{half, half, half}).points;
}

float size_of(Vec3 v) {
    return std::sqrt(dot(v, v));
}

struct Motion {
    Vec3 velocity, spin;
};

// CS_STREETSIGN_B on track 1001, thrown by an RX7 at 30 m/s, 40 frames later. It reaches the road in
// frame 51. From our engine: the flight is the same in the original.
PropBody flying_sign(const StreetPropData& props, const TrackCollision& collision) {
    for (const StreetPropClass& c : props.classes) {
        if (c.name != "CS_STREETSIGN_B") continue;
        Mat4 world = Mat4::identity();
        const Vec3 axes[3] = {{-0.798978627f, 0.598457456f, -0.0590071715f},
                              {0.590928018f, 0.763133526f, -0.261593789f},
                              {-0.111522391f, -0.24387683f, -0.963372648f}};
        for (int k = 0; k < 3; ++k) world.m[k][0] = axes[k].x, world.m[k][1] = axes[k].y, world.m[k][2] = axes[k].z;
        PropBody sign(c, props.find_shape(c.key), world, collision);
        sign.set_position({1239.80115f, -1673.43164f, 18.9690704f});
        sign.apply_impulse({}, {0.061635755f, -0.024373807f, -0.0102285082f});
        // two opposite impulses that only turn it
        const Vec3 turn{-0.00975012686f, -0.0133239748f, 0.000870114192f};
        const Vec3 arm = normalize(cross(turn, {0, 0, 1}));
        const Vec3 half = cross(turn, arm) * 0.5f;
        sign.apply_impulse(arm, half);
        sign.apply_impulse(arm * -1.0f, half * -1.0f);
        return sign;
    }
    throw std::runtime_error("no CS_STREETSIGN_B");
}

}  // namespace

NFSU_TEST(hull_gap_between_boxes) {
    const std::vector<Vec3> box = box_at({}, 1);
    const HullGap face = hull_gap(box, box_at({3, 0.5f, 0}, 1));
    check(std::fabs(face.distance - 1) < 1e-5f && std::fabs(face.on_a.x - 1) < 1e-5f &&
              std::fabs(face.on_b.x - 2) < 1e-5f,
          "face to face: " + std::to_string(face.distance));
    const HullGap corner = hull_gap(box, box_at({3, 3, 3}, 1));
    check(std::fabs(corner.distance - std::sqrt(3.0f)) < 1e-5f, "corner to corner: " + std::to_string(corner.distance));
    check(hull_gap(box, box_at({1.5f, 0, 0}, 1)).distance == 0, "boxes in each other are not apart");
}

// The corners it names are enough to find the same distance again.
NFSU_TEST(hull_gap_names_the_corners) {
    const std::vector<Vec3> a = box_at({}, 1), b = box_at({2.5f, 0.7f, 2.2f}, 1);
    const HullGap whole = hull_gap(a, b);
    std::vector<Vec3> near_a, near_b;
    for (const size_t k : whole.corners_a) near_a.push_back(a.at(k));
    for (const size_t k : whole.corners_b) near_b.push_back(b.at(k));
    const float again = hull_gap(near_a, near_b).distance;
    check(whole.distance > 0 && std::fabs(again - whole.distance) < 1e-5f,
          std::to_string(whole.distance) + " m, from its corners alone " + std::to_string(again) + " m");
}

// The machine code of Speed.exe 1.4 (0x420380 and what it calls) ran the same flight against the same polygons.
// docs/module-street-props.md, "Checked against the original".
NFSU_TEST_DATA(street_props_landing_as_original) {
    const ChunkFile file = ChunkFile::load(game_dir + "/Tracks/TRACKB1001.lzc");
    const TrackCollision collision = TrackCollision::load(file);
    PropBody sign = flying_sign(load_street_props(file), collision);
    for (int frame = 41; frame <= 50; ++frame) sign.step(kStep, collision);
    check(size_of(sign.velocity() - Vec3{12.327f, -4.875f, -3.679f}) < 0.01f, "in the air until frame 50");

    // After the contact, with the gravity of the rest of the frame.
    const Motion original[2] = {{{9.9293f, -4.1414f, -0.3582f - 9.8f * 0.00306f}, {-1.7813f, 2.3515f, 2.2701f}},
                                {{9.4457f, -3.7121f, 0.5427f - 9.8f * 0.01543f}, {-1.6717f, 3.4450f, 3.2949f}}};
    for (int i = 0; i < 2; ++i) {
        sign.step(kStep, collision);
        const Motion& want = original[i];
        const float speed_off = size_of(sign.velocity() - want.velocity) / size_of(want.velocity);
        const float spin_off = size_of(sign.spin() - want.spin) / size_of(want.spin);
        char text[120];
        std::snprintf(text, sizeof(text), "contact %d: speed off by %.2f %%, spin by %.2f %%", i + 1,
                      double(speed_off * 100), double(spin_off * 100));
        check(speed_off < 0.05f && spin_off < 0.05f, text);
    }
}
