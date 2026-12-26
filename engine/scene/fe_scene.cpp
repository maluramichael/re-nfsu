#include "scene/fe_scene.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "assets/chunk.h"
#include "assets/solid.h"
#include "assets/solid_markers.h"
#include "assets/texture_material.h"
#include "assets/texture_pack.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/log.h"
#include "fx/effects_renderer.h"
#include "gfx/world_shaders.h"
#include "scene/fe_scene_detail.h"
#include "scene/world_effects.h"

namespace nfsu {
using namespace fe_detail;
namespace {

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

namespace fe_detail {

// Flares of the lights as seen by one camera (mode 0 main, 1 environment map, 2 mirror image).
void add_flares(const FeView& view, int mode, const std::vector<fx::FlareLight>& lights,
                std::vector<fx::FlareQuad>& out) {
    const Mat4& m = view.view;
    fx::FlareView fv;
    fv.right = {m.m[0][0], m.m[1][0], m.m[2][0]};
    fv.up = {m.m[0][1], m.m[1][1], m.m[2][1]};
    fv.forward = {m.m[0][2], m.m[1][2], m.m[2][2]};
    const Vec3 t{m.m[3][0], m.m[3][1], m.m[3][2]};
    fv.eye = (fv.right * t.x + fv.up * t.y + fv.forward * t.z) * -1.0f;
    fv.focal_pixels = view.projection.m[0][0] * view.width * 0.5f;
    fv.mode = mode;
    for (const fx::FlareLight& l : lights) fx::build_flare(l, fv, out);
}

}  // namespace fe_detail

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

bool FeCameraParams::operator==(const FeCameraParams& o) const {
    return elevation == o.elevation && yaw == o.yaw && distance == o.distance && roll == o.roll && fov == o.fov &&
           offset.x == o.offset.x && offset.y == o.offset.y && offset.z == o.offset.z && target.x == o.target.x &&
           target.y == o.target.y && target.z == o.target.z;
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

void FeCarSwap::request(bool have_car) {
    if (state != State::Idle) return;
    t = 0;
    state = have_car ? State::Waiting : State::Entering;
    x = have_car ? 0.0f : -15.0f;
}

bool FeCarSwap::update(float dt, bool camera_ready) {
    const float before = x;
    bool load = false;
    if (state == State::Waiting && camera_ready) {
        state = State::Leaving;
        t = 0;
    }
    if (state == State::Leaving) {
        t = std::fmin(t + dt, kSeconds);
        x = 25.0f / (kSeconds * kSeconds) * t * t;
        travel += x - before;
        if (t >= kSeconds) {
            state = State::Entering;
            t = 0;
            x = -15.0f;
            load = true;
        }
    } else if (state == State::Entering) {
        t = std::fmin(t + dt, kSeconds);
        // x = -(sin(225 + 45 t / 1.5 deg) + 1) * 3.414 * 15 (0x6cc944, 0x6cc948, 0x6ccde0, 0x6b6b38)
        x = t >= kSeconds ? 0.0f : -(std::sin((225.0f + 45.0f * t / kSeconds) * kDeg) + 1.0f) * 3.414f * 15.0f;
        travel += x - before;
        if (t >= kSeconds) state = State::Idle;
    }
    return load;
}

FrontEndScene::~FrontEndScene() = default;

FrontEndScene::FrontEndScene(GfxDevice* device, const std::string& data_dir) : textures_(device) {
    const ChunkFile roads = ChunkFile::load(path_join(data_dir, "FrontEnd\\Road_Segment.bin"));
    textures_.add_all(load_texture_packs(roads));
    materials_.add_all(load_texture_materials(roads));
    const std::vector<Solid> solids = load_solids(ChunkFile::load(path_join(data_dir, "FrontEnd\\FrontB.lzc")));
    auto find = [&](const std::string& name) -> const Solid* {
        for (const Solid& s : solids)
            if (s.name == name) return &s;
        return nullptr;
    };
    for (int i = 0; i < 9; ++i) {
        char name[32];
        if (i == 0)
            std::snprintf(name, sizeof(name), "TRFE_ROAD02_A");
        else
            std::snprintf(name, sizeof(name), "TRFE_ROAD02_%02d_A", i + 1);
        const Solid* s = find(name);
        if (s && Model::supports(*s))
            segment_.push_back(make_model(device, *s));
        else
            log_line("Frontend-Szene: %s fehlt", name);
    }
    load_variants(device, solids, data_dir);
    if (const Solid* s = find("SKYDOME"))
        if (Model::supports(*s)) sky_ = make_model(device, *s);
    if (segment_.empty()) throw std::runtime_error("Frontend-Szene: keine Straßensegmente in FrontB.lzc");
    add_shared_textures(data_dir);
    shaders_ = std::make_unique<WorldShaders>(device, headlight_ramp_texels());
    flares_ = std::make_unique<fx::EffectsRenderer>(device, data_dir);
    log_line(
        "Frontend-Szene: %zu Straßenteile, Himmel %s, %zu Texturen, Spiegelstraße %s%s, Umgebungsstraße %s, "
        "%zu Lampen je Segment",
        segment_.size(), sky_ ? "ja" : "nein", textures_.size(), mirror_.empty() ? "nein" : "ja", wet_ ? " (nass)" : "",
        environment_.empty() ? "nein" : "ja", lamp_markers_.size());
}

std::unique_ptr<Model> FrontEndScene::make_model(GfxDevice* device, const Solid& solid) {
    used_textures_.insert(used_textures_.end(), solid.texture_hashes.begin(), solid.texture_hashes.end());
    return std::make_unique<Model>(device, solid);
}

// Variants per render pass (0x4ada60): _Z for the reflection, _Y for the environment map; only piece 0 has them.
void FrontEndScene::load_variants(GfxDevice* device, const std::vector<Solid>& solids, const std::string& data_dir) {
    for (const auto& m : segment_) wet_ = wet_ || mesh_effect(m->mesh_flags()) == WorldEffect::Reflect;
    const auto markers = load_solid_markers(ChunkFile::load(path_join(data_dir, "FrontEnd\\FrontB.lzc")));
    for (const Solid& s : solids) {
        if (s.name == "TRFE_ROAD02_A") {
            const auto it = markers.find(s.hash);
            if (it == markers.end()) continue;
            for (const SolidMarker& m : it->second)
                if (m.hash == string_hash("TRFE_ROAD02_FLARE"))
                    lamp_markers_.push_back({m.position(), {m.matrix.m[2][0], m.matrix.m[2][1], m.matrix.m[2][2]}});
        }
        if (!Model::supports(s)) continue;
        if (s.name == "TRFE_ROAD02_Z") mirror_.push_back(make_model(device, s));
        if (s.name == "TRFE_ROAD02_Y") environment_.push_back(make_model(device, s));
    }
}

void FrontEndScene::release_device_objects() {
    shaders_->release_default_pool();
    reflection_ = nullptr;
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

// Segment k at x = sides * 100 - frac - k * 100 (0x4ae530/0x4ae650): the road moves to -x, the car stands still.
void FrontEndScene::draw_road(GfxDevice* device, const RoadPass& road, const FeView& view) const {
    for (const WorldPass pass : {WorldPass::Opaque, WorldPass::Blended})
        for (int k = 0; k <= 2 * road.sides; ++k) {
            Mat4 world = Mat4::identity();
            world.m[3][0] = segment_x(k, road.sides);
            world.m[3][2] = fe_detail::kRoadZ;
            for (const auto& m : *road.models) {
                const bool wet =
                    road.reflection && mesh_effect(m->mesh_flags()) == WorldEffect::Reflect && m->vertex_stride() == 24;
                const RoadMesh mesh{*m, world, pass, wet ? road.reflection : nullptr};
                if (wet)
                    draw_wet(device, mesh, view);
                else
                    draw_dry(device, mesh, view);
            }
        }
}

float FrontEndScene::segment_x(int k, int sides) const {
    return float(sides - k) * kSegment - std::fmod(motion_.position, kSegment);
}

std::vector<fx::FlareLight> FrontEndScene::lamps(int sides) const {
    std::vector<fx::FlareLight> out;
    for (int k = 0; k <= 2 * sides; ++k)
        for (const auto& marker : lamp_markers_) {
            fx::FlareLight l;
            l.position = marker.first + Vec3{segment_x(k, sides), 0, kRoadZ};
            l.direction = normalize(marker.second);
            l.type = kLampFlare;
            out.push_back(l);
        }
    return out;
}

void FrontEndScene::draw_flares(GfxDevice* device, const FeView& view,
                                const std::vector<fx::FlareLight>& car_lights) const {
    std::vector<fx::FlareQuad> quads;
    add_flares(view, 0, lamps(kMainSides), quads);
    add_flares(view, 0, car_lights, quads);
    flares_->draw_flares(device, quads, view.view * view.projection);
}

}  // namespace nfsu
