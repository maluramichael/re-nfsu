// The race's rear view mirror: when it shows and what is in it (scene/rear_view.h).
#include "race_mode.h"

#include "gfx/model.h"
#include "graphics_wiring.h"
#include "scene/world_effects.h"
#include "scene_util.h"

namespace nfsu::app {

bool RaceSession::mirror_shown() const {
    if (split() || scene_) return false;
    RearViewState s;
    s.option = ctx_.settings.options.hud_mirror;
    s.pov = views_[0].chase->pov();
    s.look_back = views_[0].input.held(GameAction::LookBack);
    s.special_camera = views_[0].chase->special_mode() != 0 || views_[0].chase->drag_camera_shown();
    s.drift = sim_->drift() != nullptr;
    s.race_over = sim_->race().racer(0).finished;
    return rear_view_shown(s);
}

// 0x409768..0x409862, before the player view: world (detail level 5, no sky), the other cars, particles, light glows
// and lamp flares from the mirror camera into the mirror target.
void RaceSession::draw_mirror(GfxDevice* d3d, const CarScene& scene) {
    if (!mirror_.begin(d3d)) return;
    const Mat4 player = sim_->racer(0).vehicle->world_matrix();
    CityView view;
    view.eye = rear_view_eye(player);
    view.view = rear_view_matrix(player);
    view.forward = view_forward(view.view);
    view.projection = rear_view_projection();
    view.viewport_width = float(mirror_.width());
    view.flags = mirror_view_flags(reverse_);
    view.time = clock_;
    if (crowd_) view.figures = &crowd_->figures();
    view.moving_models = &moving_models_;
    view.sky = false;
    view.options = world_render_options(ctx_.settings.graphics);
    view.options.road_reflection = 0;
    view.options.headlights = 0;
    CarScene cars = scene;
    cars.view = view.view;
    cars.projection = view.projection;
    view.draw_cars = [&](GfxDevice* d) { draw_cars(d, cars, CarPass::Mirror, 0); };
    city_->draw(d3d, textures_, view);
    views_[0].fx->draw_overlays(view.view, view.projection, view.viewport_width, {0, true});
    mirror_.finish(d3d, textures_);
}

}  // namespace nfsu::app
