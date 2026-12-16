#include "scene/fe_scene.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "assets/chunk.h"
#include "assets/solid.h"
#include "assets/texture_material.h"
#include "assets/texture_pack.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/log.h"

namespace nfsu {
namespace {
constexpr float kDeg = 3.14159265f / 180.0f;
constexpr float kSegment = 100.0f;  // Länge eines Segments in m (gemessen an TRFE_ROAD02_A .. 09_A)
constexpr float kLoop = 200.0f;     // Schleifenlänge (0x4ae530)
constexpr float kRoadZ = 0.291f;    // z-Versatz der Straße (0x4ae650)
constexpr int kSegments = 5;        // Segmente in der Hauptansicht

Vec3 rotate_x(Vec3 v, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {v.x, v.y * c - v.z * s, v.y * s + v.z * c};
}
Vec3 rotate_z(Vec3 v, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {v.x * c - v.y * s, v.x * s + v.y * c, v.z};
}
// Rodrigues: v um die Einheitsachse k um a drehen.
Vec3 rotate_axis(Vec3 v, Vec3 k, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return v * c + cross(k, v) * s + k * (dot(k, v) * (1 - c));
}
float angle_lerp(float a, float b, float s) {
    float d = std::fmod(b - a, 360.0f);
    if (d > 180) d -= 360;
    if (d < -180) d += 360;
    return a + d * s;
}
Vec3 lerp(Vec3 a, Vec3 b, float s) {
    return a + (b - a) * s;
}
}  // namespace

FeCameraParams FeCameraParams::orbit() {
    return {};
}

FeCameraParams FeCameraParams::preset0() {
    FeCameraParams p;
    p.elevation = 87.239f;
    p.yaw = 223.068f;
    p.distance = 3.19f;
    p.roll = 6.626f;
    p.fov = 68.466f;
    p.offset = {0.736f, 0.92f, 0};
    p.target = {0, -0.92f, 0.859f};
    return p;
}

FeCameraParams FeCameraParams::pose(const std::array<float, 11>& v) {
    FeCameraParams p;
    p.yaw = v[0];
    p.elevation = v[1];
    p.distance = v[2];
    p.offset = {v[3], v[4], v[5]};
    p.fov = v[6];
    p.roll = v[7];
    p.target = {v[8], v[9], v[10]};
    return p;
}

FeCameraParams FeCameraParams::blend(const FeCameraParams& a, const FeCameraParams& b, float s) {
    FeCameraParams r;
    r.elevation = a.elevation + (b.elevation - a.elevation) * s;
    r.yaw = angle_lerp(a.yaw, b.yaw, s);
    r.distance = a.distance + (b.distance - a.distance) * s;
    r.roll = angle_lerp(a.roll, b.roll, s);
    r.fov = a.fov + (b.fov - a.fov) * s;
    r.offset = lerp(a.offset, b.offset, s);
    r.target = lerp(a.target, b.target, s);
    return r;
}

Vec3 fe_camera_eye(const FeCameraParams& p) {
    const Vec3 local = {-p.offset.x, -p.offset.y, -(p.offset.z + p.distance)};
    return rotate_z(rotate_x(local, -p.elevation * kDeg), -p.yaw * kDeg);
}

Mat4 fe_camera_view(const FeCameraParams& p) {
    const Vec3 eye = fe_camera_eye(p);
    const Vec3 dir = normalize(p.target - eye);
    // ComputeBankedUpVector 0x483860: oben um die Blickachse gerollt (Vorzeichen vermutet).
    const Vec3 up = rotate_axis({0, 0, 1}, dir, p.roll * kDeg);
    return Mat4::look_at(eye, p.target, up);
}

float fe_camera_transition_seconds(const FeCameraParams& a, const FeCameraParams& b) {
    float dyaw = std::fabs(std::fmod(b.yaw - a.yaw, 360.0f));
    if (dyaw > 180) dyaw = 360 - dyaw;
    const float t = (std::fabs(b.elevation - a.elevation) + dyaw + 2.0f * std::fabs(b.fov - a.fov)) * 0.0055f;
    return t < 0.3f ? 0.3f : t;
}

void FeIdleOrbit::update(float dt, const FeCameraParams& base) {
    idle += dt;
    if (!active()) return;
    const float t = idle - kThreshold;
    const float wave = std::fmin(std::fmax(std::sin(6.28318531f * std::fmod(t, 29.0f) / 29.0f), -0.5f), 0.5f);
    yaw += 0.15f * dt * 60.0f;
    elevation =
        std::fmin(std::fmax(elevation + 0.05f * wave * dt * 60.0f, 85.0f - base.elevation), 140.0f - base.elevation);
}

void FeRoadMotion::update(float dt, float target_kmh) {
    time += dt;
    const float step = 10.0f * dt;  // 10 km/h je Sekunde (0x4ae222..0x4ae381)
    if (speed_kmh < target_kmh)
        speed_kmh = std::fmin(speed_kmh + step, target_kmh);
    else
        speed_kmh = std::fmax(speed_kmh - step, target_kmh);
    const float meters = shown_kmh() * (1000.0f / 3600.0f) * dt;
    position = std::fmod(position + meters, kLoop);
    distance += meters;
}

float FeRoadMotion::shown_kmh() const {
    // Pendeln ±(2 sin(0,125 t + 51) + 3 sin(0,2 t + 117)) km/h, ab 20 km/h voll, unter 5 km/h aus (Bogenmaß wie
    // im Original übergeben; Spezifikation .local/fe-scene-spec.md Abschnitt 1.5).
    float w = (speed_kmh - 5.0f) / 15.0f;
    w = w < 0 ? 0 : (w > 1 ? 1 : w);
    return speed_kmh + w * (2.0f * std::sin(0.125f * time + 51.0f) + 3.0f * std::sin(0.2f * time + 117.0f));
}

FrontEndScene::FrontEndScene(IDirect3DDevice9* device, const std::string& data_dir) : textures_(device) {
    const ChunkFile roads = ChunkFile::load(path_join(data_dir, "FrontEnd\\Road_Segment.bin"));
    textures_.add_all(load_texture_packs(roads));
    materials_.add_all(load_texture_materials(roads));
    const std::vector<Solid> solids = load_solids(ChunkFile::load(path_join(data_dir, "FrontEnd\\FrontB.lzc")));
    auto find = [&](const std::string& name) -> const Solid* {
        for (const Solid& s : solids)
            if (s.name == name) return &s;
        return nullptr;
    };
    auto make = [&](const Solid& s) {
        used_textures_.insert(used_textures_.end(), s.texture_hashes.begin(), s.texture_hashes.end());
        return std::make_unique<Model>(device, s);
    };
    for (int i = 0; i < 9; ++i) {
        char name[32];
        if (i == 0)
            std::snprintf(name, sizeof(name), "TRFE_ROAD02_A");
        else
            std::snprintf(name, sizeof(name), "TRFE_ROAD02_%02d_A", i + 1);
        const Solid* s = find(name);
        if (s && Model::supports(*s))
            segment_.push_back(make(*s));
        else
            log_line("Frontend-Szene: %s fehlt", name);
    }
    if (const Solid* s = find("SKYDOME"))
        if (Model::supports(*s)) sky_ = make(*s);
    if (segment_.empty()) throw std::runtime_error("Frontend-Szene: keine Straßensegmente in FrontB.lzc");
    add_shared_textures(data_dir);
    log_line("Frontend-Szene: %zu Straßenteile, Himmel %s, %zu Texturen", segment_.size(), sky_ ? "ja" : "nein",
             textures_.size());
}

// Das Spiel sucht Texturen in allen geladenen Paketen (Solid_ResolveTextures 0x53f9b0, Texture_FindByHash 0x5461c0),
// also auch im ständig geladenen GLOBALB.BUN: dort liegt HEADLIGHTGLOW, der Lichtschein an den Pfeilern (additiv).
// Findet es nichts, nimmt es DEFAULTALPHA (0x735514), eine vollständig durchsichtige Textur. Ohne beides zeichnet die
// Engine ihre weiße Ersatztextur deckend: beige Vierecke an der Decke.
void FrontEndScene::add_shared_textures(const std::string& data_dir) {
    const ChunkFile global = ChunkFile::load(path_join(data_dir, "Global\\GLOBALB.BUN"));
    const std::vector<TextureImage> images = load_texture_packs(global);
    const std::vector<TextureMaterial> materials = load_texture_materials(global);
    uint32_t default_alpha = string_hash("DEFAULTALPHA");  // ohne const: sonst C4307 (v141)
    for (uint32_t wanted : used_textures_) {
        if (textures_.contains(wanted)) continue;
        uint32_t source = default_alpha;
        for (const TextureImage& image : images)
            if (image.hash == wanted) source = wanted;
        for (const TextureImage& image : images) {
            if (image.hash != source) continue;
            TextureImage copy = image;
            copy.hash = wanted;
            textures_.add(copy);
        }
        for (TextureMaterial material : materials) {
            if (material.hash != source) continue;
            material.hash = wanted;
            materials_.add_all({material});
        }
    }
}

void FrontEndScene::draw(IDirect3DDevice9* device, const Mat4& view, const Mat4& projection) const {
    setup_fixed_function(device);
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetRenderState(D3DRS_FOGENABLE, FALSE);  // kein Nebel im Frontend (Werte werden nie gelesen)
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view));
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&projection));
    if (sky_) {
        // Himmel zuerst mit Einheitsmatrix (CarOverlays_QueueByView, eigentlich der Himmel), ohne Tiefe.
        device->SetRenderState(D3DRS_ZENABLE, FALSE);
        sky_->draw(device, textures_, Mat4::identity(), &materials_);
        device->SetRenderState(D3DRS_ZENABLE, TRUE);
    }
    // Segment k bei x = 2 * 100 - frac - k * 100 (0x4ae530/0x4ae650): die Straße wandert nach -x, das Auto steht.
    const float frac = std::fmod(motion_.position, kSegment);
    for (WorldPass pass : {WorldPass::Opaque, WorldPass::Blended})
        for (int k = 0; k < kSegments; ++k) {
            Mat4 world = Mat4::identity();
            world.m[3][0] = 2 * kSegment - frac - float(k) * kSegment;
            world.m[3][2] = kRoadZ;
            for (const auto& m : segment_) m->draw(device, textures_, world, &materials_, pass);
        }
}

}  // namespace nfsu
