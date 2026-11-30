#include "viewer_modes.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

#include "assets/chunk.h"
#include "assets/track_data.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/device.h"
#include "physics/track_collision.h"
#include "platform/window.h"
#include "scene_util.h"

namespace nfsu::app {
namespace {

std::unique_ptr<CarModel> load_car(Context& ctx, TextureCache& textures) {
    const Options& opt = ctx.options;
    const CarCatalog catalog(opt.data_dir);
    catalog.upload_textures(textures);
    CarOptions o;
    if (!opt.paint.empty()) o.paint = opt.paint;
    o.rim = opt.rim;
    return std::make_unique<CarModel>(ctx.device.get(), textures, assemble_car(catalog, opt.car, o));
}

}  // namespace

TrackViewer::TrackViewer(Context& ctx, const std::string& track) : ctx_(ctx), textures_(ctx.device.get()) {
    const Options& opt = ctx.options;
    const int id = std::atoi(track.c_str());
    city_ = std::make_unique<City>(ctx.device.get(), textures_, opt.data_dir, id);
    car_ = load_car(ctx, textures_);

    // Start: erster Routenknoten, Richtung zum zweiten, Höhe aus der Kollision (Rückfall: Schätzung der Stadt,
    // der erste Knoten kann auf einem Mittelstreifen ohne Boden liegen, docs/module-collision.md).
    const ChunkFile trackb = ChunkFile::load(path_join(path_join(opt.data_dir, "Tracks"), "TRACKB" + track + ".lzc"));
    const TrackData data = load_track_data(trackb);
    const TrackCollision collision = TrackCollision::load(trackb);
    if (data.nodes.size() >= 2) {
        Vec3 start = {data.nodes[0].x, data.nodes[0].y, 0};
        if (!collision.ground_height_at(start.x, start.y, start.z)) start.z = city_->height_near(start);
        const Vec3 dir = normalize(Vec3{data.nodes[1].x - start.x, data.nodes[1].y - start.y, 0});
        car_world_ = pose_matrix({start.x, start.y, start.z + car_->ground_offset()}, std::atan2(dir.y, dir.x));
        camera_.position = start - dir * 12.0f + Vec3{0, 0, 4.0f};
        camera_.look_at(start);
        log_line("Strecke %d: Start (%.1f, %.1f, %.1f)", id, start.x, start.y, start.z);
    }
    if (opt.cam.size() == 5) {
        constexpr float kDeg = 3.14159265f / 180.0f;
        camera_.position = {opt.cam[0], opt.cam[1], opt.cam[2]};
        camera_.yaw = opt.cam[3] * kDeg;
        camera_.pitch = opt.cam[4] * kDeg;
    }
    if (opt.walls) walls_ = std::make_unique<WallOverlay>(collision);
}

void TrackViewer::update(float dt) { camera_.update(ctx_.window, dt); }

void TrackViewer::draw() {
    IDirect3DDevice9* d3d = ctx_.device.get();
    const CityView view = city_view(ctx_.device, camera_.position, camera_.position + camera_.forward(), 0.9f, false);
    city_->draw(d3d, textures_, view);
    car_->draw(d3d, textures_, car_world_);
    if (walls_) walls_->draw(d3d, camera_.position, 150.0f);
}

CarViewer::CarViewer(Context& ctx) : ctx_(ctx), textures_(ctx.device.get()) { car_ = load_car(ctx, textures_); }

void CarViewer::update(float dt) {
    const Window& w = ctx_.window;
    yaw_ += dt * (0.4f + (w.key_down(VK_RIGHT) ? 1.5f : 0) - (w.key_down(VK_LEFT) ? 1.9f : 0));
    if (w.key_down(VK_UP)) distance_ = (std::max)(3.0f, distance_ - dt * 4);
    if (w.key_down(VK_DOWN)) distance_ = (std::min)(30.0f, distance_ + dt * 4);
}

void CarViewer::draw() {
    IDirect3DDevice9* d3d = ctx_.device.get();
    // Spielwelt ist Z-oben (Caliko06 track.md: Kollision x/y eben, z Höhe), Auto x vorn, y links.
    const Vec3 eye = {std::cos(yaw_) * distance_, std::sin(yaw_) * distance_, distance_ * 0.3f};
    const Mat4 view = Mat4::look_at(eye, {0, 0, 0.5f}, {0, 0, 1});
    const Mat4 proj = Mat4::perspective(0.9f, float(ctx_.device.width()) / float(ctx_.device.height()), 0.1f, 500.0f);
    d3d->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view));
    d3d->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&proj));
    car_->draw(d3d, textures_, Mat4::identity());
}

}  // namespace nfsu::app
