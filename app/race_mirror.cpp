// The race's rear view mirror: when it shows and what is in it (scene/rear_view.h).
#include "race_mode.h"

#include "gfx/model.h"
#include "scene/world_effects.h"
#include "scene_util.h"

namespace nfsu::app {

bool RaceSession::mirror_shown() const {
    RearViewState s;
    s.option = ctx_.settings.options.hud_mirror;
    s.pov = chase_->pov();
    s.look_back = input_.held(GameAction::LookBack);
    s.special_camera = chase_->special_mode() != 0 || chase_->drag_camera_shown();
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
    view.viewport_width = float(kRearViewWidth);
    view.flags = mirror_view_flags(reverse_);
    view.time = float(clock_);
    view.sky = false;
    view.options.road_reflection = 0;
    view.options.headlights = 0;
    CarScene cars = scene;
    cars.view = view.view;
    cars.projection = view.projection;
    view.draw_cars = [&](GfxDevice* d) { draw_cars(d, cars, CarPass::Mirror); };
#if NFSU_D3D9
    setup_fixed_function(d3d);
#endif
    city_->draw(d3d, textures_, view);
    fx_->draw_overlays(view.view, view.projection, view.viewport_width);
#if NFSU_D3D9
    d3d->SetVertexShader(nullptr);
    d3d->SetPixelShader(nullptr);
#endif
    mirror_.finish(d3d, textures_);
}

}  // namespace nfsu::app
