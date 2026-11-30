#include "scene/world_effects.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

constexpr float kTwoPi = 6.28318530718f;

// 0x564b10: Winkel in 16-Bit-Einheiten mal 9.587380e-05 (0x6cc980 = 2 pi / 65536).
float angle_radians(int units) { return float(units & 0xffff) * (kTwoPi / 65536.0f); }

// _ftol (0x674898): abschneiden Richtung 0.
int ftol(float x) { return static_cast<int>(x); }

float frac_toward_zero(float x) { return x - float(ftol(x)); }

// Beschreibungen aus dem Abbild (0x6f3ef8, 0x6f3f34, 0x6f3f70, 0x6f40d8; je 14 float + Texturindex).
constexpr FlareDescriptor kCarHeadInner = {0, 64, {0, 0, 0, 0}, {100, 120, 170, 80}, 1.45f, 0.8f, 0.01f, 0.015f, 0};
constexpr FlareDescriptor kCarHeadOuter = {28, 28, {0, 0, 0, 0}, {100, 120, 140, 20}, 3.0f, 0.8f, 0.01f, 0.015f, 1};
constexpr FlareDescriptor kLamp = {30, 100, {110, 100, 75, 110}, {110, 100, 75, 150}, 1.0f, 4.0f, 0.001f, 0.1f, 2};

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
    r.m[0][0] = s.x; r.m[0][1] = u.x; r.m[0][2] = f.x;
    r.m[1][0] = s.y; r.m[1][1] = u.y; r.m[1][2] = f.y;
    r.m[2][0] = s.z; r.m[2][1] = u.z; r.m[2][2] = f.z;
    Mat4 t = Mat4::identity();
    t.m[3][0] = -eye.x;
    t.m[3][1] = -eye.y;
    t.m[3][2] = -eye.z;
    return t * r;
}

Mat4 game_projection_ydown(uint16_t fov, float aspect, float h_stretch, float near_z, float far_z) {
    const int half_h = ftol(float(fov) * h_stretch * 0.5f);  // 0x40de30..0x40de3c
    const int half_v = ftol(float(fov) * aspect * 0.5f);     // 0x40de41..0x40de4b
    const float q = far_z / (far_z - near_z);                 // 0x40de52..0x40de65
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
    h.eye = pos + forward * 0.0f + up * 0.75f;                           // 0x40a374..0x40a400
    h.direction = normalize(forward - Vec3{0, 0, 0.1f});                 // 0x40a408..0x40a436
    h.view = game_look_at(h.eye, h.eye + h.direction, {0, 0, 1});        // 0x40a473
    const uint16_t fov = uint16_t(ftol(2.5f * 10430.378f));             // 0x40a4bd..0x40a4c9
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
    t[63] = 0;  // 0xfc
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

const FlareDescriptor* flare_descriptor(int type, int layer) {
    // 0x6f4150: Typen 0..8 zeigen auf {0x6f3ef8, 0x6f3f34} (Autolichter, aus dem Abbild für 0, 7, 8 gelesen),
    // Typ 9 (Lampen) auf {0x6f40d8, 0}. Andere Typen sind hier nicht nachgelesen.
    if (type == 9) return layer == 0 ? &kLamp : nullptr;
    if (type == 0 || type == 7 || type == 8) return layer == 0 ? &kCarHeadInner : &kCarHeadOuter;
    return nullptr;
}

bool lamp_mirror_height(float lamp_z, float ground_z, float& mirror_z) {
    if (std::fabs(ground_z - lamp_z) < 0.05f) return false;  // 0x544897..0x5448ab
    mirror_z = ground_z - (lamp_z - ground_z);                // 0x5448b4..0x5448bc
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

    // Abstand (0x544a80..0x544b61: v = Auge - Lampe, dot(v, v)) und Ausblendung (0x544b66..0x544bdd).
    const Vec3 v = view.eye - pos;
    const float d2 = dot(v, v);
    const float fade_start = 32000.0f, fade_end = 40000.0f;  // Modus 0 0x6b6350/54, Modus 2 0x6b6358/5c
    if (d2 > fade_end) return 0;
    const float fade = d2 > fade_start ? 1.0f - (d2 - fade_start) / (fade_end - fade_start) : 1.0f;

    // Ausrichtung (0x544be5..0x544cbb): Richtung (Lampen: Einheitsmatrix 0x78bcc0) gegen normalize(v).
    const Vec3 to_eye = normalize(v);
    float facing = dot(to_eye, normalize(lamp.direction));
    if (lamp.flags & 1)
        facing = std::fabs(facing);
    else if (facing < 0)
        facing = 0;

    // Tiefe durch Brennweite (0x544cbb..: z des Punkts im Ansichtsraum / [view+0xc]).
    const float depth = dot(pos - view.eye, view.forward);
    const float k_raw = view.focal > 0 ? depth / view.focal : 0.0f;

    int n = 0;
    for (int layer = 0; layer < 2; ++layer) {
        const FlareDescriptor* d = flare_descriptor(lamp.type, layer);
        if (!d) continue;
        // 0x544413..0x54442e: x = min(1, pow(a, exp) * Stärke)
        float x = std::pow(facing, d->exponent) * intensity;
        if (x > 1.0f) x = 1.0f;
        const float size = (d->size1 - d->size0) * x + d->size0;  // 0x544436..0x54443d
        if (!(size > 0.0f)) continue;                              // 0x54443f..0x54444a
        const Vec3 center = pos + to_eye * d->pull;                // 0x544450..0x544472
        const float k = std::min(std::max(k_raw, d->k_min), d->k_max);  // 0x544476..0x544494
        float half = size * k;
        if (mode != 2) half *= 1.5f;  // 0x5444a9: [0x6b633c]
        float c[4];
        for (int i = 0; i < 4; ++i) c[i] = (d->color1[i] - d->color0[i]) * x + d->color0[i];
        c[3] *= fade;  // 0x5444f8
        for (float& ch : c)
            if (ch > 255.0f) ch = 255.0f;  // 0x6f41a4
        Vec3 r = view.right * half, u = view.up * half;
        if (mode == 2) {  // 0x5445a9..0x5445b3: z-Anteile mal 10 (0x6f3df4)
            r.z *= 10.0f;
            u.z *= 10.0f;
        }
        FlareQuad& q = out[n++];
        q.corner[0] = center - r + u;
        q.corner[1] = center + r + u;
        q.corner[2] = center + r - u;
        q.corner[3] = center - r - u;
        const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i = 0; i < 4; ++i) {
            q.uv[i][0] = uv[i][0];
            q.uv[i][1] = uv[i][1];
        }
        const auto byte = [](float f) { return uint32_t(uint8_t(ftol(f))); };
        q.argb = byte(c[3]) << 24 | byte(c[0]) << 16 | byte(c[1]) << 8 | byte(c[2]);
        q.texture_hash = kFlareTextureHashes[d->texture];
    }
    return n;
}

}  // namespace nfsu
