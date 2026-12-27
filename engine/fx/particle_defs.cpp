#include "fx/particle_defs.h"

#include <algorithm>

#include "core/hash.h"

namespace nfsu::fx {
namespace {

constexpr uint32_t kDefChunk = 0x35021;
constexpr uint32_t kDefVersion = 4;
constexpr size_t kDefSize = 0x220;

Mat4 read_matrix(const ByteView& r, size_t at) {
    Mat4 m;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) m.m[i][j] = r.read<float>(at + size_t(i * 16 + j * 4));
    return m;
}

Vec3 read_vec3(const ByteView& r, size_t at) {
    return {r.read<float>(at), r.read<float>(at + 4), r.read<float>(at + 8)};
}

ParticleEmitterDef read_def(const ByteView& r) {
    ParticleEmitterDef d;
    d.key = r.read<uint32_t>(0x08);
    d.texture_hash = r.read<uint32_t>(0x0c);
    d.direction_mode = r.read<uint8_t>(0x18);
    // At most 16 x 16 pictures: a larger value only comes from a broken file.
    d.atlas_u_bits = (std::min)(r.read<uint8_t>(0x19), uint8_t(4));
    d.atlas_v_bits = (std::min)(r.read<uint8_t>(0x1a), uint8_t(4));
    d.anim_rate = r.read<uint8_t>(0x1b);
    d.random_frame = r.read<uint8_t>(0x1c);
    d.random_spin = r.read<uint8_t>(0x1d);
    d.follow_owner = r.read<uint8_t>(0x1e);
    d.unused_1f = r.read<uint8_t>(0x1f);
    d.on_time = r.read<float>(0x20);
    d.on_time_var = r.read<float>(0x24);
    d.off_time = r.read<float>(0x28);
    d.off_time_var = r.read<float>(0x2c);
    d.rate = r.read<float>(0x30);
    d.rate_var = r.read<float>(0x34);
    d.life = r.read<float>(0x38);
    d.life_var = r.read<float>(0x3c);
    d.speed = r.read<float>(0x40);
    d.speed_var = r.read<float>(0x44);
    d.rotation_range = r.read<float>(0x48);
    d.spread = r.read<float>(0x4c);
    d.inherit = r.read<float>(0x50);
    d.inherit_var = r.read<float>(0x54);
    d.position_kind = r.read<int32_t>(0x58);
    d.offset = read_vec3(r, 0x60);
    d.box = read_vec3(r, 0x70);
    d.range = r.read<float>(0x80);
    d.gravity = r.read<float>(0x84);
    d.drag = r.read<float>(0x88);
    for (size_t i = 0; i < 4; ++i) {
        d.key_times[i] = r.read<float>(0x90 + i * 4);
        d.size_keys[i] = r.read<float>(0xe0 + i * 4);
        d.spin_keys[i] = r.read<float>(0xf0 + i * 4);
    }
    for (size_t i = 0; i < 16; ++i) d.color_keys[i] = r.read<float>(0xa0 + i * 4);
    d.color_curve = read_matrix(r, 0x100);
    d.size_curve = read_matrix(r, 0x140);
    d.name = r.read_string(0x180, 0x40);
    d.texture_name = r.read_string(0x1c0, 0x30);
    d.group = r.read_string(0x1f0, 0x30);
    d.group_hash = string_hash(d.group);
    return d;
}

}  // namespace

std::vector<ParticleEmitterDef> load_particle_defs(const ChunkFile& file) {
    std::vector<ParticleEmitterDef> out;
    const ByteView bytes = file.bytes();
    file.walk([&](const Chunk& c, int) {
        if (c.id != kDefChunk) return;
        // 0x402839: Daten ab (Chunk + 0x17) & ~0xf, also an der 16-Byte-Grenze nach dem Kopf.
        const ByteView data = c.aligned_payload(bytes, 16);
        if (data.size < 0x10 || data.read<uint32_t>(8) != kDefVersion) return;
        const uint32_t count = data.read<uint32_t>(0xc);
        for (uint32_t k = 0; k < count && 0x10 + (size_t(k) + 1) * kDefSize <= data.size; ++k)
            out.push_back(read_def(data.sub(0x10 + size_t(k) * kDefSize, kDefSize)));
    });
    return out;
}

std::array<float, 4> evaluate_curve(const Mat4& m, float t) {
    const float t2 = t * t;
    const float v[4] = {t2 * t, t2, t, 1.0f};
    std::array<float, 4> out{};
    for (int j = 0; j < 4; ++j)
        out[size_t(j)] = v[0] * m.m[0][j] + v[1] * m.m[1][j] + v[2] * m.m[2][j] + v[3] * m.m[3][j];
    return out;
}

}  // namespace nfsu::fx
