#include "scene/city.h"

#include <algorithm>
#include <cstring>
#include <functional>

#include "assets/texture_material.h"
#include "core/log.h"
#include "gfx/draw_helpers.h"
#include "gfx/texture_cache.h"
#include "gfx/world_shaders.h"
#include "platform/os.h"
#include "scene/city_detail.h"
#include "scene/world_effects.h"

namespace nfsu {
using city_detail::FlareVertex;
using city_detail::to_local;

// Commands are sorted by program, effect, buffer, model, texture and world, so the placements of one group follow each
// other and share one instanced draw.
City::Batch City::make_batch(const FrameState& f, WorldPass pass, size_t begin) {
    const DrawCommand& first = commands_[begin];
    Batch batch;
    batch.first = &first;
    for (size_t i = begin; i < commands_.size() && batch.count < WorldShaders::kInstanceChunk; ++i, ++batch.count) {
        const DrawCommand& c = commands_[i];
        if (c.order != first.order || c.model != first.model || c.group != first.group ||
            c.material != first.material || c.texture_hash != first.texture_hash || c.figure != first.figure)
            break;
    }
    stats_.groups_by_effect[size_t(first.effect)] += batch.count;

    const auto program = static_cast<WorldShaders::Program>(first.program);
    const bool depth = f.kind != DrawKind::Sky;
    const bool blended = pass == WorldPass::Blended;
    const bool additive = blended && first.material && first.material->blend == TextureBlend::Additive;
    const bool alpha_test = first.material && first.material->alpha_test;
    batch.pipeline = shaders_->pipeline(program, first.model->vertex_stride(),
                                        {depth, !blended && depth, blended, additive, alpha_test});
    if ((program == WorldShaders::World || program == WorldShaders::Headlight) && first.material &&
        f.options.texture_animation)
        batch.uv = texture_scroll(*first.material, f.seconds);
    const auto remap = texture_remap_.find(first.texture_hash);
    batch.texture = f.textures->find(remap != texture_remap_.end() ? remap->second : first.texture_hash);
    batch.params = batch_params(f, batch);
    return batch;
}

// Puts the matrices of a batch into the arena. The groups of a model follow each other with the same placements and
// share them.
uint32_t City::batch_params(const FrameState& f, const Batch& batch) {
    const DrawCommand* commands = batch.first;
    if (commands->figure) return figure_params(f, *commands);
    if (!batches_.empty()) {
        const Batch& last = batches_.back();
        bool same = last.count == batch.count && last.first->program == commands->program && last.uv.u == batch.uv.u &&
                    last.uv.v == batch.uv.v;
        for (uint32_t i = 0; same && i < batch.count; ++i) same = last.first[i].world == commands[i].world;
        if (same) return last.params;
    }
    const auto program = static_cast<WorldShaders::Program>(commands->program);
    const uint32_t offset = shaders_->arena_add(program, batch.count, batch.uv.u, batch.uv.v);
    for (uint32_t i = 0; i < batch.count; ++i) {
        const Mat4& world = *commands[i].world;
        shaders_->arena_set(program, offset, i, world * f.view_projection);
        if (program == WorldShaders::Headlight || program == WorldShaders::HeadlightReflect)
            shaders_->arena_set_lamp(program, offset, i, headlight_texture_matrix(world, f.headlight_vp));
        else if (program == WorldShaders::Bone)
            shaders_->arena_set_eye(offset, i, to_local(world, f.eye));
    }
    return offset;
}

void City::render_commands(GfxDevice* device, const FrameState& f, WorldPass pass) {
    shaders_->arena_reset();
    batches_.clear();
    for (size_t i = 0; i < commands_.size(); i += batches_.back().count) batches_.push_back(make_batch(f, pass, i));
    for (int p = 0; p < WorldShaders::ProgramCount; ++p) shaders_->arena_upload(static_cast<WorldShaders::Program>(p));
    draw_batches(device, f);
}

// What a program reads besides the texture of the group.
void City::bind_program_textures(GfxDevice* device, const FrameState& f, int program) const {
    const render::SamplerDesc wrap = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    const render::SamplerDesc clamp = gfx::clamp_sampler(render::Filter::Linear, render::MipFilter::Linear);
    GfxTexture* reflection = f.kind == DrawKind::Reflection ? nullptr : f.reflection;
    if (program == WorldShaders::Reflect) device->set_texture(1, reflection, wrap);
    if (program != WorldShaders::Headlight && program != WorldShaders::HeadlightReflect) return;
    device->set_texture(1, f.headlight_texture, clamp);
    device->set_texture(2, shaders_->headlight_ramp(), clamp);
    const bool wet = program == WorldShaders::HeadlightReflect;
    if (wet) device->set_texture(3, reflection, wrap);
    if (const LampShadow* shadow = shaders_->lamp_shadow())
        device->set_texture(wet ? 4 : 3, shadow->distances(), gfx::clamp_sampler(render::Filter::Point));
}

void City::draw_batches(GfxDevice* device, const FrameState& f) {
    const render::SamplerDesc wrap = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    int program = -1;
    const Batch* last = nullptr;
    for (const Batch& batch : batches_) {
        const WorldPack::ModelRange& packed = *batch.first->packed;
        if (!last || batch.pipeline != last->pipeline) device->bind_pipeline(batch.pipeline);
        if (int(batch.first->program) != program) {
            program = int(batch.first->program);
            bind_program_textures(device, f, program);
        }
        const auto p = static_cast<WorldShaders::Program>(program);
        device->bind_uniform_range(0, shaders_->arena_buffer(p), batch.params, shaders_->arena_block_size(p));
        if (!last || packed.bucket != last->first->packed->bucket) pack_.bind(device, packed.bucket);
        if (!last || batch.texture != last->texture) device->set_texture(0, batch.texture, wrap);
        device->draw_indexed(render::PrimitiveTopology::TriangleList, batch.first->group->index_count,
                             packed.index_base + batch.first->group->start_index, int32_t(packed.base_vertex),
                             batch.count, packed.vertex_count);
        last = &batch;
    }
}

void City::draw_lamp_batches(GfxDevice* device, const FrameState& f, const std::vector<FlareVertex>& verts,
                             const std::vector<uint32_t>& textures) {
    shaders_->upload_world(f.view_projection);
    render::Buffer* params = shaders_->world_params();
    const render::SamplerDesc wrap = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    city_detail::for_each_flare_run(verts, textures, [&](uint32_t texture, const std::vector<FlareVertex>& batch) {
        const TextureMaterial* mat = materials_.find(texture);
        const TextureBlend blend = mat ? mat->blend : TextureBlend::Additive;
        WorldShaders::GroupState state;
        state.depth_write = false;
        state.blend = blend != TextureBlend::None;
        state.additive = blend == TextureBlend::Additive;
        state.alpha_test = mat && mat->alpha_test;
        render::Pipeline* pipe = shaders_->pipeline(WorldShaders::World, solid_stride::kWorld, state);
        device->bind_pipeline(pipe);
        device->set_constant_buffer(0, params);
        device->set_texture(0, f.textures->find(texture), wrap);
        device->draw_immediate(render::PrimitiveTopology::TriangleList, uint32_t(batch.size()), batch.data(),
                               sizeof(FlareVertex));
    });
}

void City::draw_lamp_shadow(GfxDevice* device, const CityView& view, const FrameState& f,
                            const std::vector<int16_t>& ids) {
    FrameState lamp = f;
    lamp.view_projection = LampShadow::clip(f.headlight_vp);
    lamp.kind = DrawKind::LampShadow;
    casting_items_.clear();
    collect(view, ids, view.flags, false, Frustum(lamp.view_projection), nullptr, view.focal(), casting_items_, nullptr,
            nullptr, nullptr);
    shaders_->lamp_shadow()->begin(*device);
    draw_items(device, lamp, casting_items_, WorldPass::Opaque);
    if (!view.cast_cars) return;
    device->bind_pipeline(shaders_->pipeline(WorldShaders::LampDepth, solid_stride::kCar, {}));
    view.cast_cars(device, [&](const Mat4& world) {
        shaders_->upload_world(world * lamp.view_projection);
        device->set_constant_buffer(0, shaders_->world_params());
    });
}

void City::draw_renderer(GfxDevice* device, const CityView& view, FrameState& f, const Frustum& frustum,
                         const std::vector<int16_t>& ids, int boundary, float focal) {
    const int b = boundary;
    // Before save_state: a new size of the screen frees the old picture, which may still be bound.
    const bool wet_road = view.options.road_reflection && has_track_ && shaders_->ensure_reflection_target(device);
    const render::StateSnapshot saved = device->save_state();
    if (f.headlight && shaders_->lamp_shadow()) {
        draw_lamp_shadow(device, view, f, ids);
        device->set_render_target(saved.target);
        device->set_viewport(saved.viewport);
    }
    // 1. Road reflection (start of 0x409580): bind its target, 320 x 240 in the original, and clear it black.
    if (wet_road) {
        device->set_render_target(shaders_->reflection_target());
        device->clear(render::ClearPlanes::All, 0xff000000);

        FrameState rf = f;
        rf.headlight = false;  // Flag 0x200 gilt nur beim Einreihen der Spieleransicht
        rf.kind = DrawKind::Reflection;
        if (view.options.road_reflection > 1) {
            collect_reflected(view, ids, frustum, focal);
            draw_items(device, rf, reflected_items_, WorldPass::Opaque);
            draw_items(device, rf, reflected_items_, WorldPass::Blended);
            if (view.draw_reflected_cars) {
                view.draw_reflected_cars(device);
                device->set_render_target(shaders_->reflection_target());
            }
        }
        stats_.reflected_flares = draw_lamp_flares(device, rf, b, 2);
        if (view.draw_reflected_flares) view.draw_reflected_flares();
        device->set_render_target(saved.target);
        device->set_viewport(saved.viewport);
        f.reflection = shaders_->reflection_texture();
    }

    // 2. Spieleransicht: Himmel, Welt (undurchsichtig, dann gemischt ohne Tiefe schreiben), Lampen-Flares ohne
    //    Tiefe schreiben.
    if (view.sky && sky_ && has_track_) {
        draw_sky(device, f, view);
        stats_.sky = true;
    }
    draw_items(device, f, items_, WorldPass::Opaque);
    draw_items(device, f, items_, WorldPass::Blended);
    if (view.draw_cars) {
        view.draw_cars(device);
        device->set_render_target(saved.target);
        device->set_viewport(saved.viewport);
    }
    const std::function<void()> lamps = [&] { stats_.flares = draw_lamp_flares(device, f, b, view.cube_side ? 1 : 0); };
    if (view.flare_layer)
        view.flare_layer(lamps);
    else
        lamps();
    device->restore_state(saved);
}

}  // namespace nfsu
