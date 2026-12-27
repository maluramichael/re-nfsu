#include "scene/fe_scene.h"

#include <utility>

#include "fx/effects_renderer.h"
#include "gfx/draw_helpers.h"
#include "gfx/texture_cache.h"
#include "gfx/world_shaders.h"
#include "scene/fe_scene_detail.h"
#include "scene/world_effects.h"

namespace nfsu {
using namespace fe_detail;

void FrontEndScene::draw(GfxDevice* device, const FeView& view) {
    const render::StateSnapshot saved = device->save_state();
    if (sky_)
        sky_->draw(device, textures_, Mat4::identity(), view.view, view.projection, &materials_, WorldPass::Opaque,
                   false, false);
    draw_road(device, {&segment_, kMainSides, std::exchange(reflection_, nullptr)}, view);
    device->restore_state(saved);
}

void FrontEndScene::draw_dry(GfxDevice* device, const RoadMesh& mesh, const FeView& view) const {
    mesh.model.draw(device, textures_, mesh.world, view.view, view.projection, &materials_, mesh.pass);
}

// worldreflect: texel * vertex colour * 2 + wetness (vertex and texel alpha) * mirror image.
void FrontEndScene::draw_wet(GfxDevice* device, const RoadMesh& mesh, const FeView& view) const {
    const Model& model = mesh.model;
    const Mat4 clip = mesh.world * view.view * view.projection;
    shaders_->upload_world(clip);
    const render::SamplerDesc wrap = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    model.bind_buffers(device);
    for (const MeshGroup& g : model.groups()) {
        const uint32_t hash = model.group_texture(g);
        const TextureMaterial* mat = materials_.find(hash);
        const bool blended = mat && mat->blend != TextureBlend::None;
        if (blended != (mesh.pass == WorldPass::Blended)) continue;
        WorldShaders::GroupState state;
        state.depth_write = !blended;
        state.blend = blended;
        state.additive = mat && mat->blend == TextureBlend::Additive;
        state.alpha_test = mat && mat->alpha_test;
        render::Pipeline* pipe = shaders_->pipeline(WorldShaders::Reflect, model.vertex_stride(), state);
        device->bind_pipeline(pipe);
        device->set_constant_buffer(0, shaders_->world_params());
        device->set_texture(0, textures_.find(hash), wrap);
        device->set_texture(1, mesh.reflection, wrap);
        model.draw_group(device, g);
    }
}

void FrontEndScene::draw_reflection(GfxDevice* device, const FeView& view, const std::function<void()>& draw_car) {
    reflection_ = nullptr;
    if (!wet_ || mirror_.empty() || !shaders_->ensure_reflection_target(device)) return;
    const render::StateSnapshot saved = device->save_state();
    device->set_render_target(shaders_->reflection_target());
    device->set_viewport({0, 0, WorldShaders::kReflectionWidth, WorldShaders::kReflectionHeight});
    device->clear(render::ClearPlanes::ColorDepth, 0xff000000);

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
    reflection_ = shaders_->reflection_texture();
}

void FrontEndScene::draw_environment(GfxDevice* device, const FeView& view) const {
    const render::StateSnapshot saved = device->save_state();
    draw_road(device, {&environment_, kSideSides, nullptr}, view);
    std::vector<fx::FlareQuad> quads;
    add_flares(view, 1, lamps(kSideSides), quads);
    flares_->draw_flares(device, quads, view.view * view.projection);
    device->restore_state(saved);
}

}  // namespace nfsu
