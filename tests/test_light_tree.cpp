// The light tree of a track (assets/light_tree.h) and the street lamps on the cars (gfx/car_lighting.h).
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "assets/light_tree.h"
#include "check.h"
#include "core/file.h"
#include "gfx/car_lighting.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

using Bytes = std::vector<uint8_t>;

template <typename T>
void put(Bytes& b, size_t at, T value) {
    std::memcpy(b.data() + at, &value, sizeof(T));
}

void put_vec3(Bytes& b, size_t at, Vec3 v) {
    put(b, at, v.x);
    put(b, at + 4, v.y);
    put(b, at + 8, v.z);
}

// Appends a chunk whose payload starts at a multiple of 16, as in the game files.
void append_part(Bytes& file, uint32_t id, const Bytes& data) {
    const size_t start = file.size() + 8;
    const size_t pad = (16 - start % 16) % 16;
    Bytes head(8);
    put(head, 0, id);
    put(head, 4, static_cast<uint32_t>(pad + data.size()));
    file.insert(file.end(), head.begin(), head.end());
    file.insert(file.end(), pad, 0x11);
    file.insert(file.end(), data.begin(), data.end());
}

// A root with one leaf around the origin that lists two lamps: one of 30 m (full up to 10 m) at the origin, one far
// away. child is the box the root points to.
ChunkFile small_tree(uint16_t child) {
    Bytes header(0x1c);
    put<uint32_t>(header, 8, 3);
    put<uint32_t>(header, 0x18, 2);

    Bytes nodes(0x10 + 2 * 0x30);
    put<uint16_t>(nodes, 8, 2);
    const size_t root = 0x10, leaf = 0x40;
    put_vec3(nodes, root + 0x10, {100, 100, 100});
    put<int16_t>(nodes, root + 0xe, 1);
    put<uint16_t>(nodes, root + 0x1c, child);
    put_vec3(nodes, leaf + 0x10, {40, 40, 40});
    put<int16_t>(nodes, leaf + 0xe, -2);
    put<uint16_t>(nodes, leaf + 0x1c, 0);
    put<uint16_t>(nodes, leaf + 0x1e, 1);

    Bytes lights(2 * 0x60);
    for (size_t i = 0; i < 2; ++i) {
        const size_t at = i * 0x60;
        lights[at + 4] = 2;
        lights[at + 7] = 1;
        lights[at + 0xc] = 150;
        lights[at + 0xd] = 100;
        lights[at + 0xe] = 50;
        put<float>(lights, at + 0x1c, 30.0f);
        put<float>(lights, at + 0x30, 10.0f);
    }
    put_vec3(lights, 0x60 + 0x10, {500, 0, 0});

    Bytes parts;
    append_part(parts, 0x135001, header);
    append_part(parts, 0x135002, nodes);
    append_part(parts, 0x135003, lights);
    // An empty chunk and the pack header in front: 16 bytes, so the payloads stay aligned.
    Bytes file(8);
    Bytes pack(8);
    put<uint32_t>(pack, 0, 0x80135000u);
    put<uint32_t>(pack, 4, static_cast<uint32_t>(parts.size()));
    file.insert(file.end(), pack.begin(), pack.end());
    file.insert(file.end(), parts.begin(), parts.end());
    return ChunkFile::from_bytes(file, "small tree");
}

float luminance_at(const HarmonicCoeffs& sh, Vec3 normal) {
    float out[4];
    sh_evaluate(sh, normal, out);
    return out[0] + out[1] + out[2];
}

}  // namespace

NFSU_TEST(light_tree_query) {
    const LightTree tree = LightTree::load(small_tree(1));
    const auto weight_at = [&](Vec3 p) {
        const LightHits hits = tree.query(p);
        return hits.count == 1 ? hits.hits[0].weight : 0.0f;
    };
    check(weight_at({5, 0, 0}) == 1.0f, "full light inside the inner radius");
    // 20 m: 1 - (400 - 100) / (900 - 100) = 0.625.
    check(std::fabs(weight_at({0, 20, 0}) - 0.625f) < 1e-6f, "linear in the squared distance: 0.625 at 20 m");
    check(tree.query({0, 35, 0}).count == 0, "nothing beyond the radius");
    check(tree.query({0, 60, 0}).count == 0, "nothing outside every leaf");
    check(tree.query({0, 600, 0}).count == 0, "nothing outside the root");

    bool refused = false;
    try {
        LightTree::load(small_tree(7));
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "a box that points to a missing box is refused");
}

NFSU_TEST_DATA(light_tree_cars_1001) {
    const LightTree tree = LightTree::load(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")));
    check(tree.lights().size() == 490, "TRACKB1001: 490 lights");

    // Eight metres below every lamp that is switched on: the tree has to hand out that lamp.
    size_t lamps = 0, found = 0;
    for (const TrackLight& l : tree.lights()) {
        if (l.radius <= 0) continue;
        ++lamps;
        const LightHits hits = tree.query(l.position - Vec3{0, 0, 8});
        for (size_t i = 0; i < hits.count; ++i) found += hits.hits[i].light == &l ? 1 : 0;
    }
    check(lamps > 400 && found * 10 >= lamps * 9,
          "lamps reached from below: " + std::to_string(found) + " of " + std::to_string(lamps));

    // A car under the first lamp is brighter from above than with the studio lights alone.
    const Vec3 car = tree.lights().front().position - Vec3{0, 0, 6};
    const Vec3 forward{1, 0, 0};
    const HarmonicCoeffs studio = car_harmonics_world(forward, CarLightingScene::InGame);
    const HarmonicCoeffs street = car_harmonics_world(forward, CarLightingScene::InGame, car, tree.query(car));
    check(luminance_at(street, {0, 0, 1}) > luminance_at(studio, {0, 0, 1}) * 1.05f, "the lamp above lights the roof");
}
