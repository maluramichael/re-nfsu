#include "assets/street_props.h"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace nfsu {
namespace {

constexpr uint32_t kClasses = 0x00034026, kPlaces = 0x00034027;
constexpr size_t kClassStride = 0x100, kPlaceStride = 0x70;

Vec3 read_vec3(ByteView row, size_t at) {
    return {row.read<float>(at), row.read<float>(at + 4), row.read<float>(at + 8)};
}

StreetPropClass read_class(ByteView row, const std::string& file) {
    StreetPropClass c;
    c.name = row.read_string(0x08, 0x18);
    c.mass = row.read<float>(0x20);
    for (size_t r = 0; r < 3; ++r)
        for (size_t k = 0; k < 3; ++k) c.inertia[r][k] = row.read<float>(0x30 + r * 16 + k * 4);
    c.yaw_inertia = row.read<float>(0x70);
    c.key = row.read<uint32_t>(0x80);
    c.centre_of_mass = read_vec3(row, 0xb0);
    c.life = row.read<float>(0xc0);
    c.release_limit = row.read<float>(0xc4);
    c.restitution = row.read<float>(0xcc);
    c.surface = row.read<uint32_t>(0xd4);
    c.smack_type = row.read<uint32_t>(0xdc);
    c.friction = row.read<float>(0xe0);
    c.keep = row.read<uint32_t>(0xe4);
    if (!(c.mass > 0) || !std::isfinite(c.mass)) throw std::runtime_error(file + ": mass of street prop " + c.name);
    return c;
}

StreetPropPlace read_place(ByteView row) {
    StreetPropPlace p;
    p.class_key = row.read<uint32_t>(0x00);
    p.section = row.read<int16_t>(0x04);
    p.placement = row.read<int16_t>(0x06);
    p.model = row.read<uint32_t>(0x08);
    p.box_min = read_vec3(row, 0x10);
    p.box_max = read_vec3(row, 0x20);
    for (size_t r = 0; r < 4; ++r)
        for (size_t k = 0; k < 4; ++k) p.world.m[r][k] = row.read<float>(0x30 + r * 16 + k * 4);
    return p;
}

}  // namespace

const StreetPropClass* StreetPropData::find_class(uint32_t key) const {
    for (const StreetPropClass& c : classes)
        if (c.key == key) return &c;
    return nullptr;
}

const CollisionShape* StreetPropData::find_shape(uint32_t key) const {
    for (const CollisionShape& s : shapes)
        if (s.key == key) return &s;
    return nullptr;
}

StreetPropData load_street_props(const ChunkFile& trackb) {
    StreetPropData data;
    trackb.walk([&](const Chunk& c, int) {
        if (c.id != kClasses && c.id != kPlaces) return;
        const ByteView rows = c.aligned_payload(trackb.bytes(), 16);
        const size_t stride = c.id == kClasses ? kClassStride : kPlaceStride;
        for (size_t o = 0; o + stride <= rows.size; o += stride) {
            if (c.id == kClasses)
                data.classes.push_back(read_class(rows.sub(o, stride), trackb.name()));
            else
                data.places.push_back(read_place(rows.sub(o, stride)));
        }
    });
    if (!data.classes.empty()) data.shapes = load_collision_shapes(trackb);
    return data;
}

}  // namespace nfsu
