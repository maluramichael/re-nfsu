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
#if NFSU_D3D9
#include "gfx/com_ptr.h"
#include "gfx/shader.h"
#else
#include "gfx/native_render.h"
#endif
#include "gfx/world_shaders.h"
#include "scene/world_effects.h"

namespace nfsu {
namespace {
constexpr float kDeg = 3.14159265f / 180.0f;
constexpr float kSegment = 100.0f;  // Länge eines Segments in m (gemessen an TRFE_ROAD02_A .. 09_A)
constexpr float kLoop = 200.0f;     // Schleifenlänge (0x4ae530)
constexpr float kRoadZ = 0.291f;    // z-Versatz der Straße (0x4ae650)
constexpr int kMainSides = 2;       // segments each side of the car in the main view (0x6fb048)
constexpr int kSideSides = 1;       // in reflection and environment map (0x6fb04c, 0x6fb050)
constexpr int kLampFlare = 9;       // flare type of the ceiling lamps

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

#if NFSU_D3D9
// Fixed function with the camera of the view, unlit.
void set_camera(GfxDevice* device, const FeView& view) {
    setup_fixed_function(device);
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view.view));
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&view.projection));
}
#endif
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

void FrontEndScene::draw(GfxDevice* device, const FeView& view) const {
#if NFSU_D3D9
    set_camera(device, view);  // kein Nebel im Frontend (Werte werden nie gelesen)
    if (sky_) {
        // Himmel zuerst mit Einheitsmatrix (CarOverlays_QueueByView, eigentlich der Himmel), ohne Tiefe.
        device->SetRenderState(D3DRS_ZENABLE, FALSE);
        sky_->draw(device, textures_, Mat4::identity(), &materials_);
        device->SetRenderState(D3DRS_ZENABLE, TRUE);
    }
    draw_road(device, {&segment_, kMainSides, reflection_}, view);
#else
    const render::StateSnapshot saved = device->save_state();
    if (sky_)
        sky_->draw(device, textures_, Mat4::identity(), view.view, view.projection, &materials_, WorldPass::Opaque,
                   false, false);
    draw_road(device, {&segment_, kMainSides, reflection_}, view);
    device->restore_state(saved);
#endif
}

// Segment k at x = sides * 100 - frac - k * 100 (0x4ae530/0x4ae650): the road moves to -x, the car stands still.
float FrontEndScene::segment_x(int k, int sides) const {
    return float(sides - k) * kSegment - std::fmod(motion_.position, kSegment);
}

void FrontEndScene::draw_road(GfxDevice* device, const RoadPass& road, const FeView& view) const {
    const Mat4 view_projection = view.view * view.projection;
    for (const WorldPass pass : {WorldPass::Opaque, WorldPass::Blended})
        for (int k = 0; k <= 2 * road.sides; ++k) {
            Mat4 world = Mat4::identity();
            world.m[3][0] = segment_x(k, road.sides);
            world.m[3][2] = kRoadZ;
            for (const auto& m : *road.models) {
                const bool wet =
                    road.reflection && mesh_effect(m->mesh_flags()) == WorldEffect::Reflect && m->vertex_stride() == 24;
                if (!wet) {
#if NFSU_D3D9
                    m->draw(device, textures_, world, &materials_, pass);
#else
                    m->draw(device, textures_, world, view.view, view.projection, &materials_, pass);
#endif
                    continue;
                }
#if NFSU_D3D9
                shaders_->bind(device, WorldShaders::Reflect);
                set_vs_matrix(device, 0, world * view_projection);
#else
                (void)view_projection;
#endif
                draw_wet(device, *m, road.reflection, pass, world, view);
            }
        }
}

// worldreflect: texel * vertex colour * 2 + wetness (vertex and texel alpha) * mirror image.
void FrontEndScene::draw_wet(GfxDevice* device, const Model& model, GfxTexture* reflection, WorldPass pass,
                             const Mat4& world, const FeView& view) const {
#if NFSU_D3D9
    (void)world;
    (void)view;
    device->SetVertexDeclaration(shaders_->world_declaration());
    model.bind_buffers(device);
    device->SetTexture(1, reflection);
    for (DWORD stage = 0; stage < 2; ++stage)
        for (const D3DSAMPLERSTATETYPE filter : {D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER})
            device->SetSamplerState(stage, filter, D3DTEXF_LINEAR);
    for (const MeshGroup& g : model.groups()) {
        const uint32_t hash = model.group_texture(g);
        const TextureMaterial* mat = materials_.find(hash);
        const bool blended = mat && mat->blend != TextureBlend::None;
        if (blended != (pass == WorldPass::Blended)) continue;
        device->SetRenderState(D3DRS_ALPHATESTENABLE, mat && mat->alpha_test ? TRUE : FALSE);
        device->SetRenderState(D3DRS_ALPHAREF, 0xaa);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, blended ? TRUE : FALSE);
        device->SetRenderState(D3DRS_ZWRITEENABLE, blended ? FALSE : TRUE);
        if (blended) {
            device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            device->SetRenderState(D3DRS_DESTBLEND,
                                   mat->blend == TextureBlend::Additive ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
        }
        device->SetTexture(0, textures_.find(hash));
        model.draw_group(device, g);
    }
    device->SetTexture(1, nullptr);
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
#else
    const Mat4 clip = world * view.view * view.projection;
    shaders_->upload_world_batch(&clip, 1, 0.0f, 0.0f);
    const render::SamplerDesc wrap = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    model.bind_buffers(device);
    for (const MeshGroup& g : model.groups()) {
        const uint32_t hash = model.group_texture(g);
        const TextureMaterial* mat = materials_.find(hash);
        const bool blended = mat && mat->blend != TextureBlend::None;
        if (blended != (pass == WorldPass::Blended)) continue;
        const bool additive = mat && mat->blend == TextureBlend::Additive;
        const bool alpha_test = mat && mat->alpha_test;
        render::Pipeline* pipe = shaders_->pipeline(WorldShaders::Reflect, model.vertex_stride(), true, !blended,
                                                    blended, additive, alpha_test);
        device->bind_pipeline(pipe);
        device->set_constant_buffer(0, shaders_->params(WorldShaders::Reflect));
        device->set_texture(0, textures_.find(hash), wrap);
        device->set_texture(1, reflection, wrap);
        model.draw_group(device, g);
    }
#endif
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

void FrontEndScene::draw_reflection(GfxDevice* device, const FeView& view, const std::function<void()>& draw_car) {
    reflection_ = nullptr;
    if (!wet_ || mirror_.empty() || !shaders_->ensure_reflection_target(device)) return;
#if NFSU_D3D9
    ComPtr<IDirect3DSurface9> old_target, old_depth;
    device->GetRenderTarget(0, old_target.put());
    device->GetDepthStencilSurface(old_depth.put());
    D3DVIEWPORT9 old_viewport = {};
    device->GetViewport(&old_viewport);
    device->SetRenderTarget(0, shaders_->reflection_surface());
    device->SetDepthStencilSurface(shaders_->reflection_depth());
    const D3DVIEWPORT9 vp = {0, 0, WorldShaders::kReflectionWidth, WorldShaders::kReflectionHeight, 0.0f, 1.0f};
    device->SetViewport(&vp);
    device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff000000, 1.0f, 0);

    set_camera(device, view);
    draw_road(device, {&mirror_, kSideSides, nullptr}, view);
    if (draw_car) {
        setup_fixed_function(device);
        draw_car();
        device->SetVertexShader(nullptr);
        device->SetPixelShader(nullptr);
    }
    // Lamp flares in mode 2: at the mirrored height (record +0x1c = -z), 0x6b6358/5c.
    std::vector<fx::FlareLight> mirrored = lamps(kSideSides);
    for (fx::FlareLight& l : mirrored) l.position.z = -l.position.z;
    FeView target = view;
    target.width = float(WorldShaders::kReflectionWidth);
    std::vector<fx::FlareQuad> quads;
    add_flares(target, 2, mirrored, quads);
    flares_->draw_flares(device, quads, view.view * view.projection);

    device->SetRenderTarget(0, old_target.get());
    device->SetDepthStencilSurface(old_depth.get());
    device->SetViewport(&old_viewport);
#else
    const render::StateSnapshot saved = device->save_state();
    device->set_render_target(shaders_->reflection_target());
    device->set_viewport({0, 0, WorldShaders::kReflectionWidth, WorldShaders::kReflectionHeight});
    device->clear(true, true, false, 0xff000000, 1.0, 0);

    draw_road(device, {&mirror_, kSideSides, nullptr}, view);
    if (draw_car) {
        draw_car();
        device->set_render_target(shaders_->reflection_target());
        device->set_viewport({0, 0, WorldShaders::kReflectionWidth, WorldShaders::kReflectionHeight});
    }
    // Lamp flares in mode 2: at the mirrored height (record +0x1c = -z), 0x6b6358/5c.
    std::vector<fx::FlareLight> mirrored = lamps(kSideSides);
    for (fx::FlareLight& l : mirrored) l.position.z = -l.position.z;
    FeView target = view;
    target.width = float(WorldShaders::kReflectionWidth);
    std::vector<fx::FlareQuad> quads;
    add_flares(target, 2, mirrored, quads);
    flares_->draw_flares(device, quads, view.view * view.projection);
    device->restore_state(saved);
#endif
    reflection_ = shaders_->reflection_texture();
}

void FrontEndScene::draw_environment(GfxDevice* device, const FeView& view) const {
#if NFSU_D3D9
    set_camera(device, view);
    draw_road(device, {&environment_, kSideSides, nullptr}, view);
    std::vector<fx::FlareQuad> quads;
    add_flares(view, 1, lamps(kSideSides), quads);
    flares_->draw_flares(device, quads, view.view * view.projection);
#else
    const render::StateSnapshot saved = device->save_state();
    draw_road(device, {&environment_, kSideSides, nullptr}, view);
    std::vector<fx::FlareQuad> quads;
    add_flares(view, 1, lamps(kSideSides), quads);
    flares_->draw_flares(device, quads, view.view * view.projection);
    device->restore_state(saved);
#endif
}

}  // namespace nfsu
