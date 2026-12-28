#include "gfx/car_lighting.h"

#include <cmath>

namespace nfsu {
namespace {

// .rdata-Konstanten von SH_AddDirectionalLight 0x5416e0 (Speicherabbild, als float gelesen).
constexpr float kY00 = 0.282095f;      // 0x6cc8a4
constexpr float kY1 = 0.488603f;       // 0x6cc8a0
constexpr float kY2Cross = 1.092548f;  // 0x6cc89c
constexpr float kY20 = 0.315392f;      // 0x6cc898
constexpr float kY22 = 0.546274f;      // 0x6cc894
constexpr float kA0 = 0.886227f;       // 0x6cc890
constexpr float kC5 = 0.247708f;       // 0x6cc88c
constexpr float kC1 = 0.429043f;       // 0x6cc888
constexpr float kC3 = 0.743125f;       // 0x6cc884
constexpr float kC1x2 = 0.858086f;     // 0x6cc880
constexpr float kC2x2 = 1.023328f;     // 0x6cc87c

constexpr float kPairWeight = 1.0f;   // [0x6b6344]
constexpr float kBackLight = -0.05f;  // [0x6cca98]

// PathB 0x542e40: Farbe / 255 ([0x6cc970]), Helligkeit 0.29 r + 0.54 g + 0.17 b ([0x6cccc4], [0x6ccccc], [0x6cccc8]),
// Summe mal [0x6f3ee0] = 1 in 0x542dc0, über [0x6f3ee4] = 2 stattdessen 2 / Summe.
constexpr float kInv255 = 1.0f / 255.0f;
constexpr float kLumR = 0.29f, kLumG = 0.54f, kLumB = 0.17f;
constexpr float kFalloffScale = 1.0f;
constexpr float kSaturationLimit = 2.0f;
constexpr float kLampGain = 1.5f;  // [0x6b6340], colour of a street lamp in 0x542e40
// 0x541fc0 mit ([0x6f3e04], [0x6f3e08], [0x6f3e0c]) = (1.0, 1, 0.8); rgb nur bei [0x735540] != 0. Im ganzen Code
// stehen nur Leser (0x54344f, 0x543f97), kein Schreiber mit fester Adresse: als 0 angenommen (vermutet).
constexpr float kRgbNorm = 1.0f;
constexpr float kAlphaNorm = 0.8f;
constexpr bool kNormalizeRgb = false;

// Tabellen 0x6f3e18 (Frontend) und 0x6f3e78 (Rennen), je sieben Einträge ab +0xc (Speicherabbild).
const std::array<StudioLight, 7> kFrontEndLights = {{{40, 30, 221.82f}, {295, 15, 144.59f}, {180, 50, 67.66f}}};
const std::array<StudioLight, 7> kInGameLights = {{{40, 30, 172}, {295, 15, 123}, {180, 50, 141}}};

// Angle16SinCos 0x564bd0 auf dem 16-Bit-Winkel. Das Spiel rechnet mit Taylor-Reihen bis x^9 nach Faltung auf
// [-pi/2, pi/2]; std::sin/std::cos weichen davon um weniger als 1e-6 ab.
void angle16_sin_cos(float degrees, float& s, float& c) {
    // 0x542367: ftol(Grad * 65536) / 360 (Ganzzahl, Rundung zur Null), dann nur die unteren 16 Bit (movzx ax).
    const int scaled = static_cast<int>(degrees * 65536.0f);
    const uint16_t a16 = static_cast<uint16_t>(scaled / 360);
    const double rad = a16 * 9.587379924285257e-05;  // [0x6cc980] = 2 pi / 65536
    s = static_cast<float>(std::sin(rad));
    c = static_cast<float>(std::cos(rad));
}

}  // namespace

void sh_add_directional_light(HarmonicCoeffs& sh, const float color[4], float weight, Vec3 d) {
    const float zz3 = d.z * d.z * 3.0f - 1.0f;  // [0x6cc7ac] = 3, [0x6cc7bc] = 1
    const float xx_yy = d.x * d.x - d.y * d.y;
    for (int ch = 0; ch < 4; ++ch) {
        const float c = color[ch] * weight;
        const float y20 = c * kY20 * zz3;
        const float y22 = c * kY22 * xx_yy * kC1;
        const float cross = c * kY2Cross;
        const float lin = c * kY1;
        sh.c[0][ch] += kY00 * c * kA0 - y20 * kC5;
        sh.c[1][ch] += y22;
        sh.c[2][ch] -= y22;
        sh.c[3][ch] += y20 * kC3;
        sh.c[4][ch] += d.x * cross * d.y * kC1x2;
        sh.c[5][ch] += d.x * cross * d.z * kC1x2;
        sh.c[6][ch] += cross * d.y * d.z * kC1;  // Original: 0.429043, nicht 0.858086
        sh.c[7][ch] += lin * d.x * kC2x2;
        sh.c[8][ch] += lin * d.y * kC2x2;
        sh.c[9][ch] += lin * d.z * kC2x2;
    }
}

void sh_add_light_pair(HarmonicCoeffs& sh, const float color[4], Vec3 dir) {
    sh_add_directional_light(sh, color, kPairWeight, dir);
    const float back[4] = {color[0] * kBackLight, color[1] * kBackLight, color[2] * kBackLight, color[3] * kBackLight};
    sh_add_directional_light(sh, back, kPairWeight, dir * -1.0f);
}

void sh_normalize(HarmonicCoeffs& sh, bool normalize_rgb, float rgb_norm, bool normalize_alpha, float alpha_norm) {
    auto channel_norm2 = [&](int ch) {
        float s = 0;
        for (int k = 0; k < 10; ++k) s += sh.c[k][ch] * sh.c[k][ch];
        return s;
    };
    if (normalize_rgb) {
        float m = 0;
        for (int ch = 0; ch < 3; ++ch) m = std::fmax(m, channel_norm2(ch));
        if (std::sqrt(m) > 0) {
            const float f = rgb_norm / std::sqrt(m);
            for (int k = 0; k < 10; ++k)
                for (int ch = 0; ch < 3; ++ch) sh.c[k][ch] *= f;
        }
    }
    if (normalize_alpha) {
        const float l = std::sqrt(channel_norm2(3));
        if (l > 0) {
            const float f = alpha_norm / l;
            for (int k = 0; k < 10; ++k) sh.c[k][3] *= f;
        }
    }
}

float sh_light_falloff(float x) {
    // Das Spiel rechnet auf der x87 mit 80 Bit; double kommt dem näher als float.
    const double t = x;
    const double p = 1.0 + 0.24999868869781494 * t + 0.03125758469104767 * t * t + 0.002591371303424239 * t * t * t +
                     0.00017156200192403048 * t * t * t * t + 5.430199962574989e-06 * t * t * t * t * t +
                     6.906000180606497e-07 * t * t * t * t * t * t;
    return static_cast<float>(1.0 / (p * p * p * p));
}

void sh_evaluate(const HarmonicCoeffs& sh, Vec3 n, float out[4]) {
    const float basis[10] = {1, n.x * n.x, n.y * n.y, n.z * n.z, n.x * n.y, n.z * n.x, n.y * n.z, n.x, n.y, n.z};
    for (int ch = 0; ch < 4; ++ch) {
        float s = 0;
        for (int k = 0; k < 10; ++k) s += sh.c[k][ch] * basis[k];
        out[ch] = s;
    }
}

HarmonicCoeffs sh_to_local(const HarmonicCoeffs& world, const Mat4& m) {
    // n_welt = n_lokal * R (Zeilen von R = Autoachsen in der Welt). Quadratischer Teil Q' = R Q R^T, linearer l' = R l.
    HarmonicCoeffs out;
    for (int ch = 0; ch < 4; ++ch) {
        const float q[3][3] = {{world.c[1][ch], world.c[4][ch] * 0.5f, world.c[5][ch] * 0.5f},
                               {world.c[4][ch] * 0.5f, world.c[2][ch], world.c[6][ch] * 0.5f},
                               {world.c[5][ch] * 0.5f, world.c[6][ch] * 0.5f, world.c[3][ch]}};
        const float l[3] = {world.c[7][ch], world.c[8][ch], world.c[9][ch]};
        float rq[3][3] = {}, r2[3][3] = {}, rl[3] = {};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                for (int k = 0; k < 3; ++k) rq[i][j] += m.m[i][k] * q[k][j];
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                for (int k = 0; k < 3; ++k) r2[i][j] += rq[i][k] * m.m[j][k];
        for (int i = 0; i < 3; ++i)
            for (int k = 0; k < 3; ++k) rl[i] += m.m[i][k] * l[k];
        out.c[0][ch] = world.c[0][ch];
        out.c[1][ch] = r2[0][0];
        out.c[2][ch] = r2[1][1];
        out.c[3][ch] = r2[2][2];
        out.c[4][ch] = r2[0][1] * 2;
        out.c[5][ch] = r2[2][0] * 2;
        out.c[6][ch] = r2[1][2] * 2;
        out.c[7][ch] = rl[0];
        out.c[8][ch] = rl[1];
        out.c[9][ch] = rl[2];
    }
    return out;
}

const std::array<StudioLight, 7>& studio_lights(CarLightingScene scene) {
    return scene == CarLightingScene::FrontEnd ? kFrontEndLights : kInGameLights;
}

Vec3 studio_light_direction(const StudioLight& light) {
    // 0x542360(a, b, 1): (sin b cos a, sin b sin a, cos b) mit a = Azimut + 180 ([0x6ccb3c]), b = 90 ([0x6cccd4]) -
    // Höhe.
    float sa, ca, sb, cb;
    angle16_sin_cos(light.azimuth + 180.0f, sa, ca);
    angle16_sin_cos(90.0f - light.elevation, sb, cb);
    return {sb * ca, sb * sa, cb};
}

Vec3 light_frame_to_world(Vec3 d, Vec3 camera_forward) {
    const Vec3 f = normalize(camera_forward);
    const Vec3 s = normalize(cross(f, Vec3{0, 0, 1}));
    const Vec3 r = normalize(cross(f, s));
    // (-y, -z, x) * transpose([s r f] als Spalten) = -y s - z r + x f
    return s * -d.y + r * -d.z + f * d.x;
}

Vec3 local_eye_position(const Mat4& m, Vec3 eye) {
    const Vec3 rel = eye - Vec3{m.m[3][0], m.m[3][1], m.m[3][2]};
    // Mit der Transponierten der Drehung: Komponente je Autoachse.
    const Vec3 local = {rel.x * m.m[0][0] + rel.y * m.m[0][1] + rel.z * m.m[0][2],
                        rel.x * m.m[1][0] + rel.y * m.m[1][1] + rel.z * m.m[1][2],
                        rel.x * m.m[2][0] + rel.y * m.m[2][1] + rel.z * m.m[2][2]};
    // 0x542cd8: Länge (w ist 0), auf [2.78, 2.78] begrenzt, Richtung normiert (0x567450) und damit skaliert.
    return normalize(local) * kLocalEyeDistance;
}

HarmonicCoeffs car_harmonics_world(Vec3 camera_forward, CarLightingScene scene, Vec3 car_position,
                                   const LightHits& lamps) {
    struct Light {
        Vec3 dir;
        float color[4];
    };
    const auto& table = studio_lights(scene);
    std::array<Light, 7 + LightHits::kMax> lights{};
    float sum = 0;
    size_t count = 0;
    const auto add = [&](Vec3 dir, float r, float g, float b) {
        const float luminance = kLumG * g + kLumR * r + kLumB * b;
        lights[count++] = {dir, {r, g, b, luminance}};
        sum += luminance;
    };
    for (const StudioLight& s : table) {
        const float v = s.intensity * kInv255;
        add(normalize(light_frame_to_world(studio_light_direction(s), camera_forward)), v, v, v);
    }
    // Die Laternen stehen in der Welt, ohne den Kamerarahmen.
    for (size_t i = 0; i < lamps.count; ++i) {
        const TrackLight& lamp = *lamps.hits[i].light;
        const float k = lamps.hits[i].weight * kLampGain * kInv255;
        const Vec3 to = lamp.position - car_position;
        const Vec3 dir = to.x != 0 || to.y != 0 || to.z != 0 ? normalize(to) : Vec3{1, 0, 0};
        add(dir, lamp.color[0] * k, lamp.color[1] * k, lamp.color[2] * k);
    }
    float scale = 1.0f - sh_light_falloff(sum * kFalloffScale);
    if (sum > kSaturationLimit) scale = kSaturationLimit / sum;
    HarmonicCoeffs sh;
    for (size_t i = 0; i < count; ++i) {
        Light& l = lights[i];
        for (float& c : l.color) c *= scale;
        sh_add_light_pair(sh, l.color, l.dir);
    }
    sh_normalize(sh, kNormalizeRgb, kRgbNorm, true, kAlphaNorm);
    return sh;
}

}  // namespace nfsu
