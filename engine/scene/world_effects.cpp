#include "scene/world_effects.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

constexpr float kTwoPi = 6.28318530718f;

// 0x564b10: Winkel in 16-Bit-Einheiten mal 9.587380e-05 (0x6cc980 = 2 pi / 65536).
float angle_radians(int units) {
    return float(units & 0xffff) * (kTwoPi / 65536.0f);
}

// _ftol (0x674898): abschneiden Richtung 0.
int ftol(float x) {
    return static_cast<int>(x);
}

float frac_toward_zero(float x) {
    return x - float(ftol(x));
}

}  // namespace

WorldEffect mesh_effect(uint32_t mesh_flags) {
    // Tabelle 0x701440 (aus dem Abbild): {0x01, 4, 0}, {0x40, 2, 0}, {0x80, 5, 0}, {0, 0, 0}.
    if (mesh_flags & 0x01) return WorldEffect::Bone;
    if (mesh_flags & 0x40) return WorldEffect::Reflect;
    if (mesh_flags & 0x80) return WorldEffect::Car;
    return WorldEffect::World;
}

WorldEffect remap_effect(WorldEffect slot, bool in_headlight, const WorldRenderOptions& o) {
    // 0x40c926..0x40c966: Tabelle wählen; 0x40c96b..: Zeiger der Tabelle an Stelle des Platzes, 0 = bleibt.
    if (in_headlight && o.headlights != 0) {
        if (o.road_reflection == 0) {  // 0x706818: {slot1, 0, slot1, 0, 0, 0, 0}
            if (slot == WorldEffect::World || slot == WorldEffect::Reflect) return WorldEffect::Headlight;
            return slot;
        }
        // 0x706798: {slot1, 0, slot3, 0, 0, 0, 0}
        if (slot == WorldEffect::World) return WorldEffect::Headlight;
        if (slot == WorldEffect::Reflect) return WorldEffect::HeadlightReflect;
        return slot;
    }
    if (o.road_reflection == 0 && slot == WorldEffect::Reflect) return WorldEffect::World;  // 0x706898
    return slot;
}

uint32_t reflection_view_flags(bool reverse) {
    // 0x53e290 mit eax = 0x800: | 0x10, Typ 4 keine Spieleransicht, Fahrtrichtung, 0x800 -> | 0x40.
    return view_flag::Reflection | 0x10u | (reverse ? 0x04u : 0x08u) | view_flag::MirrorBelow;
}

uint32_t mirror_view_flags(bool reverse) {
    return view_flag::Mirror | 0x20u | 0x10u | (reverse ? 0x04u : 0x08u);
}

int choose_lod_for_view(uint32_t view_flags, const int16_t min_size[6], const bool present[6], int size,
                        int quality_mode) {
    if (size <= 1) return -1;  // 0x445f4e
    int lod = -1;
    if (view_flags & view_flag::Reflection) {
        if (min_size[4] <= size && present[4]) lod = 4;  // 0x445f8c: Schwelle +0x20, Solid +0x34
    } else if (view_flags & view_flag::Mirror) {
        if (min_size[5] <= size && present[5]) lod = 5;  // Schwelle +0x22, Solid +0x38
    } else {
        for (int i = 0; i < 4; ++i)
            if (min_size[i] <= size && present[i]) {
                lod = i;
                break;
            }
    }
    if (quality_mode == 2 && lod == 0) {
        // [0x736128] == 2: statt Stufe 0 die nächste vorhandene 1..3 (Schwelle egal).
        for (int i = 1; i < 4; ++i)
            if (present[i]) return i;
    }
    // Modus 1 (nur Stufe 5 oder die gröbste) setzt RenderFrame 0x40a580 nie; nicht umgesetzt.
    return lod;
}

Mat4 reflected_placement_matrix(const Mat4& world) {
    Mat4 m = world;
    m.m[2][2] = -m.m[2][2];  // 0x445ec0: *(float *)(matrix + 0x28) = -*(float *)(matrix + 0x28)
    return m;
}

Mat4 game_look_at(Vec3 eye, Vec3 target, Vec3 up) {
    const Vec3 f = normalize(target - eye);
    const Vec3 s = normalize(cross(f, up));  // 0x40b7a0..: (f.z * -up.y) - (-up.z * f.y) = (f x up).x
    const Vec3 u = normalize(cross(f, s));
    Mat4 r = Mat4::identity();
    r.m[0][0] = s.x;
    r.m[0][1] = u.x;
    r.m[0][2] = f.x;
    r.m[1][0] = s.y;
    r.m[1][1] = u.y;
    r.m[1][2] = f.y;
    r.m[2][0] = s.z;
    r.m[2][1] = u.z;
    r.m[2][2] = f.z;
    Mat4 t = Mat4::identity();
    t.m[3][0] = -eye.x;
    t.m[3][1] = -eye.y;
    t.m[3][2] = -eye.z;
    return t * r;
}

Mat4 game_projection_ydown(uint16_t fov, float aspect, float h_stretch, float near_z, float far_z) {
    const int half_h = ftol(float(fov) * h_stretch * 0.5f);  // 0x40de30..0x40de3c
    const int half_v = ftol(float(fov) * aspect * 0.5f);     // 0x40de41..0x40de4b
    const float q = far_z / (far_z - near_z);                // 0x40de52..0x40de65
    Mat4 p;
    p.m[0][0] = std::cos(angle_radians(half_h)) / std::sin(angle_radians(half_h));
    p.m[1][1] = -std::cos(angle_radians(half_v)) / std::sin(angle_radians(half_v));
    p.m[2][2] = q;
    p.m[2][3] = 1.0f;
    p.m[3][2] = -q * near_z;
    p.m[3][3] = 0.0f;
    return p;
}

HeadlightProjector headlight_projector(const Mat4& car_world) {
    const Vec3 forward{car_world.m[0][0], car_world.m[0][1], car_world.m[0][2]};
    const Vec3 up{car_world.m[2][0], car_world.m[2][1], car_world.m[2][2]};
    const Vec3 pos{car_world.m[3][0], car_world.m[3][1], car_world.m[3][2]};
    HeadlightProjector h;
    h.eye = pos + forward * 0.0f + up * 0.75f;                                  // 0x40a374..0x40a400
    h.direction = normalize(forward - Vec3{0, 0, 0.1f});                        // 0x40a408..0x40a436
    h.view = game_look_at(h.eye, h.eye + h.direction, {0, 0, 1});               // 0x40a473
    const uint16_t fov = uint16_t(ftol(2.5f * 10430.378f));                     // 0x40a4bd..0x40a4c9
    h.projection = game_projection_ydown(fov, 0.6002401f, 1.0f, 1.0f, 100.0f);  // Typ 8: 0x40de0f..0x40de1b
    h.view_projection = h.view * h.projection;
    return h;
}

Mat4 headlight_texture_matrix(const Mat4& world, const Mat4& vp) {
    Mat4 s = Mat4::identity();
    s.m[3][0] = 0.5f;
    s.m[3][1] = 0.5f;
    return world * vp * s;
}

std::array<uint32_t, 64> headlight_ramp_texels() {
    std::array<uint32_t, 64> t{};
    for (int i = 33; i <= 48; ++i) t[size_t(i)] = 0xffffffffu;  // Byte 0x84..0xc0
    uint32_t v = 0xef;
    for (int i = 49; i <= 62; ++i, v -= 0x10) t[size_t(i)] = v * 0x01010101u;  // 0xc4..0xf8
    t[63] = 0;                                                                 // 0xfc
    return t;
}

UvOffset texture_scroll(const TextureMaterial& m, float t) {
    UvOffset o;
    if (m.scroll == 0) return o;
    if (m.scroll == 3) {  // 0x40f5b8..0x40f5da
        o.u = float(m.scroll_static_u) * -3.0517578125e-05f;
        o.v = float(m.scroll_static_v) * -3.0517578125e-05f;
        return o;
    }
    if (m.scroll == 2) t = float(ftol(t / (float(m.scroll_step) * 0.00390625f)));  // 0x40ec3e..0x40ec5f
    o.u = frac_toward_zero(t * float(m.scroll_speed_u) * 3.0517578125e-05f);       // 0x40ec63..0x40ec82
    o.v = frac_toward_zero(t * float(m.scroll_speed_v) * 3.0517578125e-05f);       // 0x40ecd3..0x40ecf2
    return o;
}

int texture_anim_frame(int fps, int count, float seconds) {
    if (count <= 0) return 0;
    return ftol(float(fps) * seconds) % count;  // 0x545f27..0x545f35
}

bool lamp_mirror_height(float lamp_z, float ground_z, float& mirror_z) {
    if (std::fabs(ground_z - lamp_z) < 0.05f) return false;  // 0x544897..0x5448ab
    mirror_z = ground_z - (lamp_z - ground_z);               // 0x5448b4..0x5448bc
    return true;
}

int lamp_flare_quads(const LampFlareInput& lamp, const FlareView& view, int mode, float intensity, FlareQuad out[2]) {
    Vec3 pos = lamp.position;
    if (mode == 2) {
        if (!lamp.has_mirror) return 0;  // 0x544944..0x544957
        pos.z = lamp.mirror_z;
    }
    // Sichtkörper: Modus 0 Punkt (0x40dc60), Modus 2 im Spiel ein Quader um den Punkt (0x40db20, vermutet gleich).
    const float cx = pos.x * view.view_projection.m[0][0] + pos.y * view.view_projection.m[1][0] +
                     pos.z * view.view_projection.m[2][0] + view.view_projection.m[3][0];
    const float cy = pos.x * view.view_projection.m[0][1] + pos.y * view.view_projection.m[1][1] +
                     pos.z * view.view_projection.m[2][1] + view.view_projection.m[3][1];
    const float cz = pos.x * view.view_projection.m[0][2] + pos.y * view.view_projection.m[1][2] +
                     pos.z * view.view_projection.m[2][2] + view.view_projection.m[3][2];
    const float cw = pos.x * view.view_projection.m[0][3] + pos.y * view.view_projection.m[1][3] +
                     pos.z * view.view_projection.m[2][3] + view.view_projection.m[3][3];
    if (cw <= 0 || cx < -cw || cx > cw || cy < -cw || cy > cw || cz < 0 || cz > cw) return 0;

    // Ab hier wie die Autolichter: fx::build_flare (Abstand, Ausrichtung, Lagen 0x5443f0, Tabelle 0x6f4150).
    fx::FlareLight light;
    light.position = pos;
    light.direction = normalize(lamp.direction);
    light.type = lamp.type;
    light.two_sided = (lamp.flags & 1) != 0;
    light.intensity = intensity;
    fx::FlareView fv;
    fv.eye = view.eye;
    fv.right = view.right;
    fv.up = view.up;
    fv.forward = view.forward;
    fv.focal_pixels = view.focal > 0 ? view.focal : 1e30f;  // ohne Brennweite k = 0 wie bisher
    fv.mode = mode;
    std::vector<fx::FlareQuad> quads;
    fx::build_flare(light, fv, quads);
    int n = 0;
    for (const fx::FlareQuad& fq : quads) {
        if (n == 2) break;
        FlareQuad& q = out[n++];
        for (size_t i = 0; i < 4; ++i) {
            const fx::ParticleVertex& c = fq.corners[i];
            q.corner[i] = {c.x, c.y, c.z};
            q.uv[i][0] = c.u;
            q.uv[i][1] = c.v;
        }
        q.argb = fq.corners[0].color;
        q.texture_hash = fx::kFlareTextureHashes[size_t(fq.texture)];
    }
    return n;
}

}  // namespace nfsu
