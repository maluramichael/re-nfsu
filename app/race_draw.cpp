// -mode race, the picture: each player's view, the cars in it and what lies over the views.
#include <cmath>
#include <optional>

#include "core/log.h"
#include "display.h"
#include "gfx/device.h"
#include "graphics_wiring.h"
#include "race_mode.h"
#include "scene/world_effects.h"
#include "scene_util.h"

namespace nfsu::app {

void RaceSession::draw_cars(GfxDevice* d3d, const CarScene& scene, CarPass pass, size_t player) const {
    const bool reflected = pass == CarPass::Reflection;
    const bool without_own = pass == CarPass::Mirror || drives_from_inside(player);
    for (size_t k = 0; k < models_.size(); ++k) {
        if ((without_own && k == player) || !car_shown(k) || hides_camera(k)) continue;
        CarPose pose = shown_pose(k);
        if (reflected) pose.body = reflected_placement_matrix(pose.body);
        models_[k]->draw(d3d, textures_, scene, pose);
    }
    draw_traffic(d3d, scene, reflected);
}

// Bildreihenfolge wie RenderFrame 0x40a580 und RenderFrameMain 0x409580 (Grafikstufe 3):
//   1. Cubemap der Autos (sechs Seiten, nur Welt, 0x40967c..0x40975d)
//   2. Szenenziel wählen (SceneRTSelect 0x40abd0)
//   3. City::draw: Straßenspiegelung (Ansicht 4, mit Autos), Welt der Spieleransicht, dann über den Rückruf
//      Geschwindigkeitsunschärfe 0x40cd40 und Autos, danach die Lampen-Flares
//   4. Partikel 0x404110 und Lichtschein der Autos 0x56d8d0
//   5. Szene in den Bildpuffer (0x40a6b6), danach Rennanzeige (Hud::RenderPass 0x409cd0)
namespace {

// From the middle of a model to its corners, rounded up from the model files.
constexpr float kTrainPartReach = 9, kPlaneReach = 26;  // m
constexpr float kSplitShift = 0.5f;                     // of half a split view, see city_view_of

render::Viewport viewport_of(const ScreenRect& r) {
    return {int(r.x), int(r.y), int(r.w), int(r.h)};
}

// Punkt 0.2 m außerhalb des Autos (Halbmaße 2.2 x 0.95 x 0.7 m) auf der Linie zum Auge.
Vec3 in_front_of(const Mat4& car, Vec3 eye) {
    const Vec3 center = {car.m[3][0], car.m[3][1], car.m[3][2] + 0.3f};
    const Vec3 to_eye = normalize(eye - center);
    constexpr float kHalfExtent[3] = {2.2f, 0.95f, 0.7f};
    float reach = 2.5f;
    for (int i = 0; i < 3; ++i) {
        const float along = std::fabs(dot(to_eye, Vec3{car.m[i][0], car.m[i][1], car.m[i][2]}));
        if (along * reach > kHalfExtent[i]) reach = kHalfExtent[i] / along;
    }
    return center + to_eye * (reach + 0.2f);
}

}  // namespace

void RaceSession::draw() {
    city_->pose_props(sim_->street_props().poses());
    moving_models_.clear();
    if (const Train* train = sim_->train())
        for (const Train::Part& part : train->parts())
            moving_models_.push_back({part.model, part.frame, kTrainPartReach});
    if (const Plane* plane = sim_->plane()) moving_models_.push_back({plane->model(), plane->frame(), kPlaneReach});
    GfxDevice* d3d = ctx_.device.get();
    const float width = float(ctx_.device.width()), height = float(ctx_.device.height());
    if (split_picture()) {
        // Player 1 above, player 2 below.
        const float half = std::floor(height / 2);
        draw_view(0, {0, 0, width, half});
        draw_view(1, {0, half, width, height - half});
        d3d->set_viewport(viewport_of({0, 0, width, height}));
    } else {
        draw_view(0, {0, 0, width, height});
    }
    const ScreenRect ui = ctx_.display.ui_rect(ctx_.device);
    if (mirror_shown()) mirror_.composite(d3d, ui);  // 0x409eff, before the HUD package
    if ((!scene_ || post_) && !(paused_ && pause_->hides_hud()))
        for (size_t p = 0; p < players_; ++p) views_[p].hud->draw(ui);
    if (paused_) {
        views_[0].hud->draw_package(pause_->player(), ui);
        if (const frontend::PackagePlayer* bar = pause_->bar()) views_[0].hud->draw_package(*bar, ui);
        if (const frontend::PackagePlayer* dialog = pause_->dialog()) views_[0].hud->draw_package(*dialog, ui);
    } else if (post_) {
        post_->draw_windows(*views_[0].hud, ui);
    }
    if (ctx_.window.own_pointer()) views_[0].hud->draw_pointer(pointer_, ui);
}

CityView RaceSession::city_view_of(size_t player, const ScreenRect& region) const {
    const CameraView& camera = scene_ ? scene_->camera() : views_[player].chase->camera_view();
    CityView view;
    view.eye = camera.eye;
    view.view = camera.view;
    view.forward = view_forward(view.view);
    view.projection = game_projection(camera.fov, region.w, region.h, camera.near_plane, camera.far_plane);
    // A half height picture keeps the horizontal angle and so loses the top and the bottom, the own car with it. Own
    // rule: the cut moves down (less sky, the car in the picture), the scale stays.
    if (split_picture()) view.projection.m[2][1] = kSplitShift;
    view.viewport_width = region.w;
    view.flags = player_view_flags(reverse_);
    view.time = clock_;
    if (crowd_) view.figures = &crowd_->figures();
    view.moving_models = &moving_models_;
    return view;
}

void RaceSession::draw_environment(View& own, const CityView& view, CarScene& scene) {
    if (ctx_.settings.graphics.car_reflection <= 0) return;
    GfxDevice* d3d = ctx_.device.get();
    if (!own.environment) {
        try {
            own.environment = std::make_unique<CarEnvironment>(d3d);
        } catch (const std::exception& e) {
            log_line("Rennen: keine Cubemap (%s), Autos ohne Spiegelung", e.what());
        }
    }
    if (!own.environment) return;
    const bool world = ctx_.settings.graphics.world_env_map;
    own.environment->render(
        d3d, view.eye, view.view,
        [&](const Mat4& v, const Mat4& p, int) {
            if (!world) return;
            city_->draw(d3d, textures_, cube_side_view(view, v, p, own.environment->edge()));
        },
        clear_color(), ctx_.settings.graphics.car_reflection);
    scene.environment = own.environment.get();
}

// Eigene Regel (#3993): Liegt die Sonderkamera hinter etwas, das nur das Bild kennt (Dächer, Requisiten), endet
// sie, und das Bild wird mit der Verfolgerkamera neu gezeichnet. Geprüft wird ein Rechteck knapp vor dem Auto,
// unter 60 Prozent sichtbar heißt verdeckt. Split screen has no special camera.
bool RaceSession::drop_hidden_camera(View& own, const CityView& view, const Mat4& car) const {
    GfxDevice* d3d = ctx_.device.get();
    ChaseCamera& chase = *own.chase;
    if (chase.special_mode() == 0 ||
        visible_share(d3d, view.view, view.projection, {in_front_of(car, view.eye), 1.2f, 0.7f}) >= 0.6f)
        return false;
    own.fx->end_scene();
    chase.drop_jump();
    own.fx->replace_view(chase.eye(), chase.view());
    // Ohne Unschärfe löscht niemand die Tiefe des verworfenen Bildes.
    d3d->clear(render::ClearPlanes::ColorDepth, clear_color());
    return true;
}

void RaceSession::draw_view(size_t player, const ScreenRect& region) {
    GfxDevice* d3d = ctx_.device.get();
    View& own = views_[player];
    fx::RaceEffects& fx = *own.fx;

    const GraphicsSettings& graphics = ctx_.settings.graphics;
    CityView view = city_view_of(player, region);
    const Mat4 car = shown_vehicle(player).world_matrix();
    view.headlight_car = &car;
    const std::optional<size_t> inside = drives_from_inside(player) ? std::optional(player) : std::nullopt;
    view.options = world_render_options(graphics);

    CarScene scene;
    scene.view = view.view;
    scene.projection = view.projection;
    scene.lighting = CarLightingScene::InGame;
    scene.time = float(clock_);
    scene.ground = &sim_->collision();
    scene.lamps = &city_->light_tree();
    scene.shadow = car_shadow_level(graphics);

    fx::EffectsOptions effects = effects_options(graphics);
    if (split()) effects.motion_blur = effects.light_streaks = false;
    effects.split_screen = split();
    fx.set_options(effects);
    draw_environment(own, view, scene);

    if (mirror_shown()) draw_mirror(d3d, scene);
    if (split_picture()) d3d->set_viewport(viewport_of(region));

    fx.begin_scene(clear_color(), viewport_of(region));
    view.draw_reflected_cars = [&](GfxDevice* d) {
        CarScene mirror;  // only the camera: no environment map on the reflected cars
        mirror.view = scene.view;
        mirror.projection = scene.projection;
        mirror.shadow = false;
        mirror.lamps = scene.lamps;
        draw_cars(d, mirror, CarPass::Reflection, player);
    };
    view.draw_reflected_flares = [&] {
        fx.draw_reflected_flares(view.view, view.projection, region.w, sim_->collision(), inside);
    };
    view.draw_cars = [&](GfxDevice* d) {
        fx.after_world(scene.projection.m[2][1]);
        draw_cars(d, scene, CarPass::World, player);
    };
    view.cast_cars = [&](GfxDevice* d, const CastPlacer& place) { cast_cars(d, scene, place, player); };
    view.flare_layer = [&](const std::function<void()>& draw) { fx.flare_layer(draw); };
    city_->draw(d3d, textures_, view);
    if (drop_hidden_camera(own, view, car)) {
        draw_view(player, region);  // ohne Sonderkamera, also ohne zweite Prüfung
        return;
    }
    fx.draw_overlays(view.view, view.projection, region.w, {inside});
    fx.end_scene();

    if (walls_) walls_->draw(d3d, {view.view, view.projection, view.eye, 120.0f});
}

}  // namespace nfsu::app
