#include "fx/lamp_flares.h"

#include <cmath>

namespace nfsu::fx {
namespace {

constexpr float kSizeScale = 1.5f;     // 0x6b633c, einziger Leser 0x5444a9
constexpr float kChannelMax = 255.0f;  // 0x6f41a4
constexpr float kCarRadius = 3.0f;     // 0x56d95f
constexpr int kMinCarPixels = 4;       // 0x56d98e
constexpr float kSplitSize = 0.7f;     // 0x6b5e00
constexpr uint32_t kLeftHeadlight = 0x9db90133u, kRightHeadlight = 0xd09091c6u;
constexpr uint32_t kLeftBrakelight = 0x31a66786u, kRightBrakelight = 0xbf700a79u;
constexpr float kMirrorDepth = 10.0f;  // 0x6f3df4: Modus 2 streckt z der Kantenvektoren (0x5445a9)

int ftol(float v) {
    return static_cast<int>(v);
}

Vec3 to_world_direction(const Mat4& m, Vec3 d) {
    return Vec3{m.m[0][0], m.m[0][1], m.m[0][2]} * d.x + Vec3{m.m[1][0], m.m[1][1], m.m[1][2]} * d.y +
           Vec3{m.m[2][0], m.m[2][1], m.m[2][2]} * d.z;
}

Vec3 to_world_point(const Mat4& m, Vec3 p) {
    return to_world_direction(m, p) + Vec3{m.m[3][0], m.m[3][1], m.m[3][2]};
}

}  // namespace

// Werte aus dem Speicherabbild, je 15 Wörter ab 0x6f3ef8.
const std::array<FlareLayer, 9> kFlareLayers = {{
    {0, 64, {0, 0, 0, 0}, {100, 120, 170, 80}, 1.45f, 0.8f, 0.01f, 0.015f, 0},         // 0x6f3ef8 Stern innen
    {28, 28, {0, 0, 0, 0}, {100, 120, 140, 20}, 3.0f, 0.8f, 0.01f, 0.015f, 1},         // 0x6f3f34 Ring außen
    {20, 30, {0, 0, 0, 0}, {128, 0, 0, 80}, 1.0f, 0.2f, 0.01f, 0.02f, 2},              // 0x6f3f70 Bremslicht rot
    {20, 20, {0, 0, 0, 0}, {255, 255, 255, 128}, 1.2f, 0.2f, 0.005f, 0.01f, 2},        // 0x6f3fac
    {20, 20, {0, 0, 0, 0}, {128, 128, 128, 128}, 1.0f, 0.2f, 0.005f, 0.01f, 2},        // 0x6f3fe8
    {30, 40, {128, 64, 64, 48}, {128, 64, 64, 128}, 1.0f, 1.0f, 0.01f, 0.02f, 0},      // 0x6f4024
    {30, 40, {64, 64, 128, 48}, {64, 64, 128, 128}, 1.0f, 1.0f, 0.01f, 0.02f, 0},      // 0x6f4060
    {30, 40, {128, 128, 128, 32}, {128, 128, 128, 128}, 1.0f, 1.0f, 0.01f, 0.02f, 0},  // 0x6f409c
    {30, 100, {110, 100, 75, 110}, {110, 100, 75, 150}, 1.0f, 4.0f, 0.001f, 0.1f, 2},  // 0x6f40d8
}};

// Typ -> Lagen, Tabelle 0x6f4150 (je zwei Zeiger auf die Lagen oben).
const std::array<FlareType, 10> kFlareTypes = {{
    {0, 1},
    {2, -1},
    {3, -1},
    {4, -1},
    {5, -1},
    {6, -1},
    {7, -1},
    {0, 1},
    {0, 1},
    {8, -1},
}};

const std::array<uint32_t, 3> kFlareTextureHashes = {0x8868656fu, 0x88d8e8a2u, 0x3394fe62u};

float flare_distance_fade(float distance_squared, int mode) {
    // 0x544ae0..0x544b2a: Grenzen je Modus.
    float near_limit = 32000.0f, far_limit = 40000.0f;  // 0x6b6350/54
    if (mode == 1) {
        near_limit = 3900.0f;  // 0x6b6360
        far_limit = 4000.0f;   // 0x6b6364
    } else if (mode == 2) {
        near_limit = 32000.0f;  // 0x6b6358
        far_limit = 40000.0f;   // 0x6b635c
    }
    if (distance_squared > far_limit) return -1.0f;
    if (distance_squared > near_limit) return 1.0f - (distance_squared - near_limit) / (far_limit - near_limit);
    return 1.0f;
}

void build_flare(const FlareLight& light, const FlareView& view, std::vector<FlareQuad>& out) {
    if (light.type < 0 || size_t(light.type) >= kFlareTypes.size()) return;
    const Vec3 to_eye_raw = view.eye - light.position;
    const float fade = flare_distance_fade(dot(to_eye_raw, to_eye_raw), view.mode);
    if (fade < 0) return;
    const Vec3 to_eye = normalize(to_eye_raw);
    float facing = dot(light.direction, to_eye);
    facing = light.two_sided ? std::fabs(facing) : (facing < 0 ? 0.0f : facing);
    if (view.mode == 1) facing = 0;
    const float depth = dot(light.position - view.eye, view.forward);
    const float k_raw = depth / view.focal_pixels;

    const FlareType& type = kFlareTypes[size_t(light.type)];
    for (int layer_index : {type.first, type.second}) {
        if (layer_index < 0) continue;
        const FlareLayer& L = kFlareLayers[size_t(layer_index)];
        // 0x544413..0x544436: x = min(1, pow(f, Exponent) * Stärke)
        float x = std::pow(facing, L.exponent) * light.intensity;
        if (x > 1.0f) x = 1.0f;
        const float alpha = (L.alpha1 - L.alpha0) * x + L.alpha0;
        if (alpha <= 0) continue;  // 0x54443f
        const Vec3 centre = light.position + to_eye * L.pull;
        float k = k_raw;
        if (k < L.k_min) k = L.k_min;
        if (k > L.k_max) k = L.k_max;
        float size = k * alpha;
        if (view.mode != 2) size *= kSizeScale;
        float c[4];
        for (int i = 0; i < 4; ++i) c[i] = (L.color1[i] - L.color0[i]) * x + L.color0[i];
        c[3] *= fade;
        for (float& ch : c)
            if (ch > kChannelMax) ch = kChannelMax;
        // Bytes R, G, B, A wie 0x5445b9..0x5446ec; als D3DCOLOR ARGB.
        const uint32_t color = (uint32_t(uint8_t(ftol(c[3]))) << 24) | (uint32_t(uint8_t(ftol(c[0]))) << 16) |
                               (uint32_t(uint8_t(ftol(c[1]))) << 8) | uint32_t(uint8_t(ftol(c[2])));
        Vec3 r = view.right * size, u = view.up * size;
        if (view.mode == 2) {
            r.z *= kMirrorDepth;
            u.z *= kMirrorDepth;
        }
        FlareQuad q;
        q.texture = L.texture;
        const Vec3 p[4] = {centre - r + u, centre + r + u, centre + r - u, centre - r - u};  // 0x5445e7..0x544754
        const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i = 0; i < 4; ++i) q.corners[size_t(i)] = {p[i].x, p[i].y, p[i].z, color, uv[i][0], uv[i][1]};
        out.push_back(q);
    }
}

float car_light_intensity(int type, float brake, bool traffic, bool lights_on) {
    const float head_base = traffic ? 0.0f : 1.0f;             // 0x6b5d9c bzw. 0 für Typ 3
    const float tail_base = traffic ? 0.85f : 0.7f;            // 0x6b5da4 / 0x6b5da0
    const float head = head_base + (lights_on ? 1.0f : 0.0f);  // 0x6cc7bc, Car::LightsOnForDraw 0x5693b0
    float tail = tail_base;
    if (brake > 0.05f) tail += 16.0f * brake;  // 0x6b5db0, 0x6b5dac
    const float v = type == 0 ? head : tail;
    return v > 1.0f ? 1.0f : v;
}

std::vector<FlareLight> load_lamp_flares(const ChunkFile& track_file) {
    constexpr uint32_t kRecords = 0x135102;
    constexpr size_t kRecordSize = 0x50;
    std::vector<FlareLight> out;
    const ByteView bytes = track_file.bytes();
    track_file.walk([&](const Chunk& c, int) {
        if (c.id != kRecords) return;
        const ByteView data = c.aligned_payload(bytes, 16);
        for (size_t at = 0; at + kRecordSize <= data.size; at += kRecordSize) {
            const ByteView r = data.sub(at, kRecordSize);
            if (r.read<uint8_t>(0xc) == 0) continue;
            FlareLight l;
            l.type = r.read<uint8_t>(0xd);
            l.two_sided = (r.read<uint16_t>(0xe) & 1) != 0;
            l.position = {r.read<float>(0x10), r.read<float>(0x14), r.read<float>(0x18)};
            l.direction = {r.read<float>(0x20), r.read<float>(0x24), r.read<float>(0x28)};
            l.intensity = 1.0f;
            out.push_back(l);
        }
    });
    return out;
}

FlareLight place_car_light(const CarLightMarker& marker, const Mat4& world, float intensity) {
    FlareLight light;
    light.position = to_world_point(world, marker.position);
    light.direction = normalize(to_world_direction(world, marker.direction));
    light.type = marker.type;
    light.intensity = intensity;
    return light;
}

FlareLight mirror_car_light(const CarLightMarker& marker, const Mat4& world, float intensity,
                            std::optional<float> ground_z) {
    const Vec3 p = marker.position, d = marker.direction;
    FlareLight light = place_car_light(marker, world, intensity);
    // Only the height is mirrored, x and y stay those of the light itself (0x5448cd, 0x54495f).
    light.position.z =
        ground_z ? *ground_z - (light.position.z - *ground_z) : to_world_point(world, {p.x, p.y, -p.z}).z;
    light.direction = normalize(to_world_direction(world, {d.x, d.y, -d.z}));  // 0x5449d0
    return light;
}

int car_size_in_pixels(const FlareView& view, Vec3 car) {
    const Vec3 to_car = car - view.eye;
    if (dot(to_car, view.forward) < -kCarRadius) return 0;
    const float distance = std::sqrt(dot(to_car, to_car)) - kCarRadius;
    if (distance <= kCarRadius * 0.5f) return ftol(view.focal_pixels * 2.0f);
    return ftol(view.focal_pixels / distance * kCarRadius);
}

bool car_lights_in_reach(const FlareView& view, Vec3 car, bool split_screen) {
    const int size = car_size_in_pixels(view, car);
    return (split_screen ? ftol(static_cast<float>(size) * kSplitSize) : size) >= kMinCarPixels;
}

bool BrokenLamps::has(uint32_t marker_hash) const {
    switch (marker_hash) {
        case kLeftHeadlight:
            return head_left;
        case kRightHeadlight:
            return head_right;
        case kLeftBrakelight:
            return tail_left;
        case kRightBrakelight:
            return tail_right;
        default:
            return false;
    }
}

bool is_car_light(uint32_t marker_hash, int* type) {
    switch (marker_hash) {
        case kLeftHeadlight:
        case kRightHeadlight:
        case 0x7a5bcf69u:  // dritter Scheinwerfer-Marker (Name nicht aufgelöst)
            *type = 0;
            return true;
        case kLeftBrakelight:
        case kRightBrakelight:
        case 0xa2a2fc7cu:  // dritter Bremslicht-Marker (Name nicht aufgelöst)
            *type = 1;
            return true;
        default:
            return false;
    }
}

}  // namespace nfsu::fx
