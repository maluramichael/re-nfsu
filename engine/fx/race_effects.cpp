#include "fx/race_effects.h"

#include <cmath>

#include "assets/chunk.h"
#include "assets/solid_markers.h"
#include "core/file.h"
#include "core/log.h"
#include "fx/effects_renderer.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

namespace nfsu::fx {
namespace {

constexpr float kWorldStep = 1.0f / 60.0f;
constexpr float kSparkDistance = 50.0f;  // 0x6b728c

bool is_exhaust(uint32_t h) {
    return h == marker_hash::Exhaust || h == marker_hash::LeftExhaust || h == marker_hash::RightExhaust ||
           h == marker_hash::CentreExhaust || h == marker_hash::ExhaustLeft || h == marker_hash::ExhaustRight;
}

Vec3 row(const Mat4& m, int r) {
    return {m.m[r][0], m.m[r][1], m.m[r][2]};
}

FlareView flare_view(const Mat4& view, const Mat4& projection, float viewport_width) {
    FlareView fv;
    fv.right = {view.m[0][0], view.m[1][0], view.m[2][0]};
    fv.up = {view.m[0][1], view.m[1][1], view.m[2][1]};
    fv.forward = {view.m[0][2], view.m[1][2], view.m[2][2]};
    // Auge aus der Blickmatrix zurückrechnen: eye = -(t * R^T).
    const Vec3 t = row(view, 3);
    fv.eye = (fv.right * t.x + fv.up * t.y + fv.forward * t.z) * -1.0f;
    fv.focal_pixels = projection.m[0][0] * viewport_width * 0.5f;  // [Ansicht+0xc] (0x40dd00)
    return fv;
}

// Number of a car in the particle system, where 0 means no car.
int owner_number(size_t index) {
    return static_cast<int>(index) + 1;
}

// 0x56dbba: with fewer wheels on the ground a car light is mirrored at the ground below it.
constexpr int kWheelsForOwnPlane = 3;

std::optional<float> mirror_ground(const Vehicle& car, const CarLightMarker& marker, const TrackCollision& ground) {
    if (car.wheels_on_ground() >= kWheelsForOwnPlane) return std::nullopt;
    SurfaceHit hit;
    if (!ground.surface_below(place_car_light(marker, car.world_matrix(), 0).position, hit)) return std::nullopt;
    return hit.height;
}

}  // namespace

RaceEffects::RaceEffects(GfxDevice* device, const std::string& data_dir, EffectsOptions options)
    : device_(device), options_(options), post_(device) {
    const std::string globalb = path_join(path_join(data_dir, "Global"), "GLOBALB.BUN");
    if (file_exists(globalb)) defs_ = load_particle_defs(ChunkFile::load(globalb));
    log_line("Effekte: %u Partikel-Definitionen aus GLOBALB", unsigned(defs_.size()));
    system_.set_low_detail(options_.low_detail);
    car_fx_ = std::make_unique<CarEffects>(defs_, system_);
    renderer_ = std::make_unique<EffectsRenderer>(device, data_dir);
    car_dir_ = path_join(data_dir, "Cars");
    data_dir_ = data_dir;
}

void RaceEffects::set_track(int track_id) {
    lamps_.clear();
    const std::string path = path_join(path_join(data_dir_, "Tracks"), "TRACKB" + std::to_string(track_id) + ".lzc");
    if (!file_exists(path)) return;
    lamps_ = load_lamp_flares(ChunkFile::load(path));
    log_line("Effekte: Strecke %d mit %u Lampen (0x135102)", track_id, unsigned(lamps_.size()));
}

RaceEffects::~RaceEffects() = default;

void RaceEffects::set_options(EffectsOptions options) {
    if (!options_.light_streaks && options.light_streaks) post_.reset_light_streaks();
    options_ = options;
    system_.set_low_detail(options_.low_detail);
}

void RaceEffects::load_world_emitters(int track_id) {
    const std::string path = path_join(path_join(data_dir_, "Tracks"), "TRACKB" + std::to_string(track_id) + ".lzc");
    if (!file_exists(path)) return;
    system_.clear();
    world_ = std::make_unique<WorldEmitters>(ChunkFile::load(path), defs_, system_);
    log_line("Effekte: Strecke %d mit %u Weltemittern (0x35020)", track_id, unsigned(world_emitter_count()));
}

CarMarkers load_car_markers(const std::string& car_dir, const std::string& car,
                            const std::vector<uint32_t>& solid_hashes) {
    CarMarkers out;
    const std::string path = path_join(path_join(car_dir, car), "GEOMETRY.BIN");
    if (!file_exists(path)) return out;
    const auto all = load_solid_markers(ChunkFile::load(path));
    // 0x56cc40 geht die 30 Teile des Autos durch; je Markername zählt hier der erste Fund.
    auto consider = [&](const std::vector<SolidMarker>& list) {
        for (const SolidMarker& m : list) {
            int type = 0;
            if (is_car_light(m.hash, &type)) {
                bool seen = false;
                for (const CarLightMarker& l : out.lights) seen = seen || l.hash == m.hash;
                if (!seen) out.lights.push_back({m.hash, type, m.position(), row(m.matrix, 2)});
            } else if (is_exhaust(m.hash)) {
                out.exhausts.push_back(m.matrix);
            }
        }
    };
    if (solid_hashes.empty()) {
        for (const auto& kv : all) consider(kv.second);
    } else {
        for (uint32_t h : solid_hashes) {
            auto it = all.find(h);
            if (it != all.end()) consider(it->second);
        }
    }
    log_line("Effekte: %s mit %u Lichtern, %u Auspuffmarkern", car.c_str(), unsigned(out.lights.size()),
             unsigned(out.exhausts.size()));
    return out;
}

void RaceEffects::add_car(size_t index, const std::string& car, const std::vector<uint32_t>& solid_hashes) {
    if (markers_.size() <= index) markers_.resize(index + 1);
    markers_[index] = load_car_markers(car_dir_, car, solid_hashes);
}

CarFxInput RaceEffects::car_input(size_t index, const EffectsCar& c, Vec3 eye) const {
    const Vehicle& v = *c.vehicle;
    CarFxInput in;
    in.id = owner_number(index);
    in.world = v.world_matrix();
    in.velocity = v.velocity();
    in.speed = v.speed();
    const Vec3 to_eye = eye - v.position();
    in.camera_distance = std::sqrt(dot(to_eye, to_eye));
    in.human = c.human;
    in.nitro = c.nitro;
    in.gear = float(v.gear()) + (v.shifting() ? 0.5f : 0.0f);
    in.rpm = v.rpm();
    in.idle_rpm = v.info().engine.idle_rpm;
    in.max_rpm = v.info().engine.max_rpm;
    bool found_ground = false;
    for (int i = 0; i < 4; ++i) {
        const WheelState& w = v.wheel(i);
        CarFxWheel& o = in.wheels[size_t(i)];
        o.centre = v.info().wheels[size_t(i)].position;
        o.grounded = w.grounded;
        o.surface = w.surface;
        // The original asks for the ground under the middle of the car (0x428a3c); here the first wheel on the ground
        // (guess).
        if (w.grounded && !found_ground) {
            in.ground_surface = w.surface;
            found_ground = true;
        }
        o.front = w.front;
        // Schlupf: längs wheel+0x160 (Radumfang - Fahrt), quer = Geschwindigkeit des Aufstandspunkts entlang der
        // Radquerachse (vermutet als Bedeutung von car+0x374).
        const Vec3 r = w.contact - v.position();
        const Vec3 point_velocity = v.velocity() + cross(v.up() * v.yaw_rate(), r);
        const float c_ = std::cos(w.steer), s_ = std::sin(w.steer);
        const Vec3 wheel_left = v.left() * c_ - v.forward() * s_;
        o.slip_x = w.slip_speed;
        o.slip_y = dot(point_velocity, wheel_left);
    }
    if (index < markers_.size()) in.exhausts = markers_[index].exhausts;
    return in;
}

void RaceEffects::update(float dt, const std::vector<EffectsCar>& cars, Vec3 eye, const Mat4& view) {
    cars_ = cars;
    blur_before_ = blur_;
    view_dt_ = dt;
    eye_ = eye;
    frame_ = blur_.update(eye, view, dt, options_.force_special_camera);
    log_status(dt);
    if (!options_.particles) return;
    system_.set_viewers({eye});
    car_inputs_.resize(cars.size());
    landed_.resize(cars.size());
    for (size_t i = 0; i < cars.size(); ++i) {
        if (!cars[i].vehicle) {
            landed_[i].reset();
            continue;
        }
        car_inputs_[i] = car_input(i, cars[i], eye);
        // What a car summed before it was first seen (again) is no landing.
        const float total = cars[i].vehicle->bottom_out_total();
        car_inputs_[i].bottom_out = total - landed_[i].value_or(total);
        if (!landed_[i]) landed_[i] = total;
    }
    // Weltschritt 0x420b40: erst System B bewegen (0x421012), dann je Auto die Effekte (0x4210e3).
    step_accumulator_ += dt;
    int steps = 0;
    while (step_accumulator_ >= kWorldStep && steps < 8) {
        step_accumulator_ -= kWorldStep;
        ++steps;
        if (world_) world_->update(kWorldStep);  // 0x403a60: emitters first, then the particles move
        system_.update(kWorldStep);
        for (size_t i = 0; i < cars.size(); ++i) {
            if (!cars[i].vehicle) continue;
            CarFxInput& in = car_inputs_[i];
            if (in.camera_distance <= 150.0f) car_fx_->update(in, kWorldStep);  // 0x421080: 0x6b7c54
            // Each landing counts once, also when a frame has no world step or several.
            landed_[i] = cars[i].vehicle->bottom_out_total();
            in.bottom_out = 0;
        }
    }
    if (steps == 8) step_accumulator_ = 0;
}

void RaceEffects::log_status(float dt) {
    log_timer_ -= dt;
    if (log_timer_ > 0) return;
    log_timer_ = 1.0f;
    float max_slip = 0, max_level = 0;
    if (!cars_.empty() && cars_[0].vehicle) {
        const CarFxInput in = car_input(0, cars_[0], {});
        for (int i = 0; i < 4; ++i) {
            const CarFxWheel& w = in.wheels[size_t(i)];
            const float s = std::sqrt(w.slip_x * w.slip_x + w.slip_y * w.slip_y);
            if (s > max_slip) max_slip = s;
            const float l = car_fx_->skid_level(1, i);
            if (l > max_level) max_level = l;
        }
    }
    log_line(
        "Effekte: Auge %.1f m/s, Unschärfe t %.3f Blendfaktor %u (%s), Partikel %u in %u Gruppen, "
        "Schlupf Spieler max %.1f m/s, Qualm %.2f, Lichtschein %u Vierecke, Unschärfe-Durchläufe %d",
        frame_.speed, frame_.strength, unsigned(frame_.blend), frame_.active ? "an" : "aus",
        unsigned(system_.particle_count()), unsigned(system_.group_count()), max_slip, max_level,
        unsigned(flare_quads_), post_.blur_passes());
}

void RaceEffects::contact(const BodyContact& c) {
    // 0x4212f0: horizontal distance to the camera.
    const float x = c.point.x - eye_.x, y = c.point.y - eye_.y;
    if (options_.particles && x * x + y * y < kSparkDistance * kSparkDistance) car_fx_->contact(c);
}

void RaceEffects::break_glass(const std::string& group, const Vehicle& car, Vec3 place, float strength) {
    if (!options_.particles) return;
    Mat4 frame = car.world_matrix();
    const Vec3 at = car.position() + car.forward() * place.x + car.left() * place.y + car.up() * place.z;
    frame.m[3][0] = at.x, frame.m[3][1] = at.y, frame.m[3][2] = at.z;
    car_fx_->break_glass(group, frame, car.velocity(), strength);
}

void RaceEffects::replace_view(Vec3 eye, const Mat4& view) {
    blur_ = blur_before_;
    post_.reset_light_streaks();
    frame_ = blur_.update(eye, view, view_dt_, options_.force_special_camera);
}

bool RaceEffects::begin_scene(uint32_t clear_argb, const render::Viewport& area) {
    const bool enhanced = device_->look() == render::Look::Enhanced;
    scene_active_ =
        (options_.motion_blur || options_.light_streaks || enhanced) && post_.begin_scene_target(clear_argb, area);
    if (streaks_on()) post_.fade_light_streaks(view_dt_);
    return scene_active_;
}

void RaceEffects::after_world(float horizon) {
    if (!scene_active_ || !options_.motion_blur) return;
    SpeedBlurFrame frame = frame_;
    if (horizon != 0) move_blur_centre(frame, horizon);
    post_.apply_speed_blur(frame);
}

void RaceEffects::flare_layer(const std::function<void()>& draw_flares) {
    if (streaks_on())
        post_.draw_into_streaks(draw_flares);
    else
        draw_flares();
}

void RaceEffects::draw_overlays(const Mat4& view, const Mat4& projection, float viewport_width,
                                const Onlooker& onlooker) {
    const Mat4 view_proj = view * projection;
    const Vec3 right{view.m[0][0], view.m[1][0], view.m[2][0]};
    const Vec3 up{view.m[0][1], view.m[1][1], view.m[2][1]};
    if (options_.particles) {
        const FlameView flames{onlooker.inside ? owner_number(*onlooker.inside) : 0, onlooker.mirror};
        system_.build_into(right, up, flames, particle_batches_);
        renderer_->draw_particles(device_, particle_batches_, view_proj);
    }

    flare_quads_ = 0;
    if (options_.flares) draw_flares(flare_view(view, projection, viewport_width), view_proj, onlooker.inside);
    if (streaks_on()) post_.add_light_streaks();
}

// 0x570c20 and 0x56d96d
bool RaceEffects::shows_lights(size_t index, const FlareView& view, std::optional<size_t> inside) const {
    const Vehicle* car = cars_[index].vehicle;
    return car && inside != index && car_lights_in_reach(view, car->position(), options_.split_screen);
}

void RaceEffects::draw_reflected_flares(const Mat4& view, const Mat4& projection, float viewport_width,
                                        const TrackCollision& ground, std::optional<size_t> hidden) {
    if (!options_.flares) return;
    FlareView fv = flare_view(view, projection, viewport_width);
    fv.mode = 2;
    flare_quads_scratch_.clear();
    for (size_t i = 0; i < cars_.size() && i < markers_.size(); ++i) {
        if (!shows_lights(i, fv, hidden)) continue;
        const Vehicle* car = cars_[i].vehicle;
        for (const CarLightMarker& m : markers_[i].lights) {
            if (cars_[i].broken.has(m.hash)) continue;
            const float intensity = car_light_intensity(m.type, cars_[i].brake, cars_[i].traffic);
            build_flare(mirror_car_light(m, car->world_matrix(), intensity, mirror_ground(*car, m, ground)), fv,
                        flare_quads_scratch_);
        }
    }
    renderer_->draw_flares(device_, flare_quads_scratch_, view * projection);
}

void RaceEffects::draw_flares(const FlareView& view, const Mat4& view_proj, std::optional<size_t> inside) {
    flare_quads_scratch_.clear();
    for (size_t i = 0; i < cars_.size() && i < markers_.size(); ++i) {
        if (!shows_lights(i, view, inside)) continue;
        const Mat4 world = cars_[i].vehicle->world_matrix();
        for (const CarLightMarker& m : markers_[i].lights) {
            if (cars_[i].broken.has(m.hash)) continue;
            const float intensity = car_light_intensity(m.type, cars_[i].brake, cars_[i].traffic);
            build_flare(place_car_light(m, world, intensity), view, flare_quads_scratch_);
        }
    }
    // LampFlares_Draw 0x544f30 für die Spieleransicht (Modus 0). Das Spiel geht nur die Lampen der Sektionen des
    // Grenzpolygons um die Kamera durch (0x544e90); hier alle der Strecke, die Abstandsgrenze (200 m) blendet aus.
    for (const FlareLight& lamp : lamps_) build_flare(lamp, view, flare_quads_scratch_);
    flare_quads_ = flare_quads_scratch_.size();
    // 0x409b70: with light streaks the flares go into the fading target instead of the scene.
    flare_layer([&] { renderer_->draw_flares(device_, flare_quads_scratch_, view_proj); });
}

void RaceEffects::end_scene() {
    if (scene_active_) post_.apply_post();
    scene_active_ = false;
}

}  // namespace nfsu::fx
