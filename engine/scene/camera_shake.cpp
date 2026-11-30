#include "scene/camera_shake.h"

#include <cmath>

#include "assets/chunk.h"
#include "scene/camera_math.h"

namespace nfsu {
namespace {

// Hüllkurve 0x704570 -> Daten 0x6f1390, 5 Punkte.
constexpr camera::CurvePoint kEnvelope[5] = {{0.0f, 1.0f}, {0.1f, 0.7f}, {0.3f, 0.5f}, {0.5f, 0.4f}, {1.0f, 0.0f}};

constexpr Vec3 kAxisWeight = {0.7f, 0.5f, 2.0f};  // 0x704520, 0x704524, 0x704528
constexpr float kMinImpact = 250.0f;               // 0x6b5cb0
constexpr float kMaxImpact = 600.0f;               // 0x6b5cb4
constexpr float kStrengthLo = 0.08f;               // 0x6b5cb8
constexpr float kStrengthHi = 0.16f;               // 0x6b5cbc
constexpr float kDurationLo = 0.3f;                // 0x6b5cc0
constexpr float kDurationHi = 0.7f;                // 0x6b5cc4
constexpr float kFrequency = 17.0f;                // 0x6b5c44
constexpr float kLandingStrength = 0.8f;           // 0x6cc95c
constexpr float kLandingDuration = 1.2f;           // 0x6ccc64
constexpr float kPitchScale = -1200.0f;            // 0x704510
constexpr float kYawScale = 2000.0f;               // 0x704514

constexpr uint32_t kShakePresetChunk = 0x34492;
constexpr size_t kPresetSize = 0x230;

// D3DX-Drehungen (0x40b990: Zeilen [1 0 0], [0 c s], [0 -s c]).
Mat4 rotation_x(int angle) {
    const float s = camera::sin16(angle), c = camera::cos16(angle);
    Mat4 r = Mat4::identity();
    r.m[1][1] = c;
    r.m[1][2] = s;
    r.m[2][1] = -s;
    r.m[2][2] = c;
    return r;
}
Mat4 rotation_y(int angle) {
    const float s = camera::sin16(angle), c = camera::cos16(angle);
    Mat4 r = Mat4::identity();
    r.m[0][0] = c;
    r.m[0][2] = -s;
    r.m[2][0] = s;
    r.m[2][2] = c;
    return r;
}

Vec3 transform_normal(Vec3 v, const Mat4& m) {
    return {v.x * m.m[0][0] + v.y * m.m[1][0] + v.z * m.m[2][0], v.x * m.m[0][1] + v.y * m.m[1][1] + v.z * m.m[2][1],
            v.x * m.m[0][2] + v.y * m.m[1][2] + v.z * m.m[2][2]};
}

}  // namespace

void ImpactShake::on_acceleration(Vec3 a, bool landing_view, bool pov3_drive_camera) {
    if (pov3_drive_camera) return;
    const Vec3 w = {kAxisWeight.x * a.x, kAxisWeight.y * a.y, kAxisWeight.z * a.z};
    float m = std::sqrt(dot(w, w));
    if (!(m >= kMinImpact)) return;
    if (m > kMaxImpact) m = kMaxImpact;
    const float t = (m - kMinImpact) / (kMaxImpact - kMinImpact);
    float strength = (kStrengthHi - kStrengthLo) * t + kStrengthLo;
    const float current = active_ ? camera::lookup_zero_outside(kEnvelope, 5, time_) : 0.0f;
    if (!(strength > current)) return;
    float duration = (kDurationHi - kDurationLo) * t + kDurationLo;
    if (landing_view) {
        strength *= kLandingStrength;
        duration *= kLandingDuration;
    }
    // Vec3_ScaleToLength 0x5673e0, dann 0x574e60: Richtung negiert, Kurve, Zeit 0, Dauer, Frequenz.
    const Vec3 scaled = w * (strength / std::sqrt(dot(w, w)));
    direction_ = scaled * -1.0f;
    active_ = true;
    time_ = 0;
    duration_ = duration;
    frequency_ = kFrequency;
    strength_ = strength;
}

void ImpactShake::update(float dt) {
    if (!active_) return;
    time_ = dt / duration_ + time_;
    if (time_ < kEnvelope[0].x || kEnvelope[4].x <= time_) active_ = false;
}

float ImpactShake::envelope() const {
    if (!active_) return 0;
    const int k = camera::ftol(frequency_ * time_);
    if ((~k & 1) == 0) return 0;  // ungerader Takt
    return camera::lookup_zero_outside(kEnvelope, 5, time_);
}

void ImpactShake::angles(const Mat4& view, int& pitch, int& yaw) const {
    const Vec3 v = transform_normal(direction_ * envelope(), view);
    pitch = camera::ftol((v.y + v.z) * kPitchScale);
    yaw = camera::ftol(kYawScale * v.x);
}

Mat4 ImpactShake::apply(const Mat4& view, float time_scale) const {
    if (time_scale < 1.0f) return view;  // RaceManager+0x2e0 < 1.0 (0x575051)
    int pitch = 0, yaw = 0;
    angles(view, pitch, yaw);
    // 0x575183..0x5751f0: M = Rx(pitch) * Ry(yaw) * Rz(0), Ansicht = Ansicht * M.
    return view * (rotation_x(pitch) * rotation_y(yaw));
}

std::vector<CameraShakePreset> load_camera_shake_presets(const ChunkFile& file) {
    std::vector<CameraShakePreset> out;
    const ByteView bytes = file.bytes();
    file.walk([&](const Chunk& c, int) {
        if (c.id != kShakePresetChunk) return;
        // 0x47dcd0: Anzahl = Größe / 0x230, Daten ab (Chunk + 0x17) & ~0xf.
        const ByteView data = c.aligned_payload(bytes, 16);
        const size_t count = c.payload.size / kPresetSize;
        for (size_t i = 0; i < count && (i + 1) * kPresetSize <= data.size; ++i) {
            const ByteView r = data.sub(i * kPresetSize, kPresetSize);
            CameraShakePreset p;
            p.name = r.read_string(0, 0x20);
            p.kind = r.read<int32_t>(0x20);
            p.rate = r.read<float>(0x24);
            int n = r.read<int32_t>(0x28);
            if (n < 0) n = 0;
            if (n > 32) n = 32;
            for (int k = 0; k < n; ++k) {
                CameraShakePreset::Sample s;
                s.x = r.read<float>(0x30 + static_cast<size_t>(k) * 16);
                s.y = r.read<float>(0x34 + static_cast<size_t>(k) * 16);
                p.samples.push_back(s);
            }
            out.push_back(std::move(p));
        }
    });
    return out;
}

}  // namespace nfsu
