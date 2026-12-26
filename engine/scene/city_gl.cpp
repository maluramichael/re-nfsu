#include "scene/city.h"

#include <algorithm>
#include <cstring>
#include <functional>

#include "assets/texture_material.h"
#include "core/log.h"
#include "gfx/native_render.h"
#include "gfx/texture_cache.h"
#include "gfx/world_shaders.h"
#include "platform/os.h"
#include "scene/city_detail.h"
#include "scene/world_effects.h"

namespace nfsu {
using city_detail::FlareVertex;
using city_detail::program_of;
using city_detail::to_local;

void City::render_commands(GfxDevice* device, const FrameState& f, WorldPass pass, bool reflection_pass,
                           bool depth_test, bool depth_write) {
    struct NativeBatch {
        render::Pipeline* pipeline = nullptr;
        uint32_t arena_offset = 0;
        uint32_t block_size = 0;
        GfxTexture* texture = nullptr;
        uint32_t index_count = 0;
        uint32_t first_index = 0;
        uint32_t instance_count = 0;
        WorldShaders::Program program = WorldShaders::World;
        uint8_t bucket = 0xff;
    };
    const render::SamplerDesc wrap = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    const render::SamplerDesc clamp = gfx::clamp_sampler(render::Filter::Linear, render::MipFilter::Linear);
    shaders_->arena_reset();
    std::vector<NativeBatch> batches;
    batches.reserve(commands_.size());
    for (size_t i = 0; i < commands_.size();) {
        const DrawCommand& first = commands_[i];
        const Model& m = *first.model;
        const WorldShaders::Program prog = static_cast<WorldShaders::Program>(first.program);
        const bool blended = pass == WorldPass::Blended;
        const bool additive = blended && first.material && first.material->blend == TextureBlend::Additive;
        const bool alpha_test = first.material && first.material->alpha_test;
        render::Pipeline* pipe = shaders_->pipeline(prog, m.vertex_stride(), depth_test, blended ? false : depth_write,
                                                    blended, additive, alpha_test);
        UvOffset o;
        if ((prog == WorldShaders::World || prog == WorldShaders::Headlight) && first.material &&
            f.options.texture_animation)
            o = texture_scroll(*first.material, f.seconds);
        auto remap = texture_remap_.find(first.texture_hash);
        GfxTexture* tex = f.textures->find(remap != texture_remap_.end() ? remap->second : first.texture_hash);
        const uint32_t first_index = first.packed_index_base + first.group->start_index;

        // Commands are sorted by program, effect, bucket, model, texture and world, so one model/group
        // with the same material forms a contiguous run of placements that share one instanced draw.
        size_t end = i + 1;
        for (; end < commands_.size() && end - i < WorldShaders::kInstanceChunk; ++end) {
            const DrawCommand& c = commands_[end];
            if (c.program != first.program || c.effect != first.effect || c.bucket != first.bucket ||
                c.model != first.model || c.group != first.group || c.material != first.material ||
                c.texture_hash != first.texture_hash || c.packed_index_base != first.packed_index_base)
                break;
        }

        const uint32_t batch_count = uint32_t(end - i);
        Mat4 clips[WorldShaders::kInstanceChunk] = {};
        Mat4 lamp_clips[WorldShaders::kInstanceChunk] = {};
        Vec3 local_eyes[WorldShaders::kInstanceChunk] = {};
        for (size_t k = i; k < end; ++k) {
            const DrawCommand& c = commands_[k];
            clips[k - i] = *c.world * f.view_projection;
            if (prog == WorldShaders::Headlight || prog == WorldShaders::HeadlightReflect)
                lamp_clips[k - i] = headlight_texture_matrix(*c.world, f.headlight_vp);
            else if (prog == WorldShaders::Bone)
                local_eyes[k - i] = to_local(*c.world, f.eye);
            ++stats_.groups_by_effect[size_t(c.effect)];
        }

        NativeBatch batch;
        batch.pipeline = pipe;
        batch.texture = tex;
        batch.index_count = first.group->index_count;
        batch.first_index = first_index;
        batch.instance_count = batch_count;
        batch.program = prog;
        batch.bucket = first.bucket;
        if (prog == WorldShaders::Headlight || prog == WorldShaders::HeadlightReflect)
            batch.arena_offset = shaders_->arena_add_headlight(prog, clips, lamp_clips, batch_count, o.u, o.v);
        else if (prog == WorldShaders::Bone)
            batch.arena_offset = shaders_->arena_add_bone(prog, clips, local_eyes, batch_count);
        else
            batch.arena_offset = shaders_->arena_add_world(prog, clips, batch_count, o.u, o.v);
        batch.block_size = shaders_->arena_block_size(prog);
        batches.push_back(batch);
        i = end;
    }
    for (int p = 0; p < WorldShaders::ProgramCount; ++p) {
        const auto prog = static_cast<WorldShaders::Program>(p);
        if (shaders_->arena_used(prog) == 0) continue;
        shaders_->arena_upload(prog);
    }

    int program = -1;
    int bound_bucket = -1;
    GfxTexture* bound_texture = nullptr;
    bool texture_valid = false;
    render::Pipeline* bound_pipeline = nullptr;
    for (const NativeBatch& batch : batches) {
        if (batch.pipeline != bound_pipeline) {
            device->bind_pipeline(batch.pipeline);
            bound_pipeline = batch.pipeline;
        }
        if (int(batch.program) != program) {
            program = int(batch.program);
            if (batch.program == WorldShaders::Reflect) {
                device->set_texture(1, reflection_pass ? nullptr : f.reflection, wrap);
            } else if (batch.program == WorldShaders::Headlight || batch.program == WorldShaders::HeadlightReflect) {
                device->set_texture(1, f.headlight_texture, clamp);
                device->set_texture(2, shaders_->headlight_ramp(), clamp);
                if (batch.program == WorldShaders::HeadlightReflect)
                    device->set_texture(3, reflection_pass ? nullptr : f.reflection, wrap);
            }
        }
        device->bind_uniform_range(0, shaders_->arena_buffer(batch.program), batch.arena_offset, batch.block_size);
        if (int(batch.bucket) != bound_bucket) {
            pack_.bind(device, int(batch.bucket));
            bound_bucket = int(batch.bucket);
        }
        if (!texture_valid || batch.texture != bound_texture) {
            device->set_texture(0, batch.texture, wrap);
            bound_texture = batch.texture;
            texture_valid = true;
        }
        device->draw_indexed(render::PrimitiveTopology::TriangleList, batch.index_count, batch.first_index, 0,
                             batch.instance_count);
    }
}

void City::draw_lamp_batches(GfxDevice* device, const FrameState& f, const std::vector<FlareVertex>& verts,
                             const std::vector<uint32_t>& textures) {
    const Mat4 flare_clip = f.view_projection;
    shaders_->upload_world_batch(&flare_clip, 1, 0, 0);
    render::Buffer* params = shaders_->params(WorldShaders::World);
    const render::SamplerDesc wrap = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    std::vector<FlareVertex> batch;
    batch.reserve(verts.size() / 2);
    for (size_t k = 0; k < textures.size();) {
        const uint32_t texture = textures[k];
        batch.clear();
        while (k < textures.size() && textures[k] == texture) {
            const FlareVertex* v = &verts[k * 4];
            batch.insert(batch.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
            ++k;
        }
        const TextureMaterial* mat = materials_.find(texture);
        const TextureBlend blend = mat ? mat->blend : TextureBlend::Additive;
        const bool blend_on = blend != TextureBlend::None;
        const bool additive = blend == TextureBlend::Additive;
        const bool alpha_test = mat && mat->alpha_test;
        render::Pipeline* pipe =
            shaders_->pipeline(WorldShaders::World, solid_stride::World, true, false, blend_on, additive, alpha_test);
        device->bind_pipeline(pipe);
        device->set_constant_buffer(0, params);
        device->set_texture(0, f.textures->find(texture), wrap);
        device->draw_immediate(render::PrimitiveTopology::TriangleList, uint32_t(batch.size()), batch.data(),
                               sizeof(FlareVertex));
    }
}

void City::draw_renderer(GfxDevice* device, const TextureCache& textures, const CityView& view, FrameState& f,
                         const Frustum& frustum, const std::vector<int16_t>& ids, int boundary, float focal) {
    const int b = boundary;
    (void)textures;
    const render::StateSnapshot saved = device->save_state();
    // 1. Straßenspiegelung (0x409580 Anfang): Ziel 320 x 240 wählen und schwarz löschen. The native
    //    backend updates it every other frame and reuses the previous reflection image in between.
    if (!view.options.road_reflection || !has_track_) {
        reflection_valid_ = false;
    } else if (shaders_->ensure_reflection_target(device)) {
        const bool update = !reflection_valid_ || (reflection_frame_++ & 1u) == 0;
        if (update) {
            const render::Viewport reflection_vp{0, 0, WorldShaders::kReflectionWidth, WorldShaders::kReflectionHeight};
            device->set_render_target(shaders_->reflection_target());
            device->set_viewport(reflection_vp);
            device->clear(true, true, true, 0xff000000, 1.0, 0);

            FrameState rf = f;
            rf.headlight = false;  // Flag 0x200 gilt nur beim Einreihen der Spieleransicht
            if (view.options.road_reflection > 1) {
                reflected_items_.clear();
                collect(view, ids, reflection_view_flags((view.flags & 0x04) != 0), true, frustum, nullptr, focal,
                        reflected_items_, nullptr, nullptr, nullptr);
                stats_.reflected_placements = reflected_items_.size();
                draw_items(device, rf, reflected_items_, WorldPass::Opaque, true);
                draw_items(device, rf, reflected_items_, WorldPass::Blended, true);
                if (view.draw_reflected_cars) {
                    view.draw_reflected_cars(device);
                    device->set_render_target(shaders_->reflection_target());
                    device->set_viewport(reflection_vp);
                }
            }
            stats_.reflected_flares = draw_lamp_flares(device, rf, b, 2);
            device->set_render_target(saved.target);
            device->set_viewport(saved.viewport);
            reflection_valid_ = true;
        }
        f.reflection = shaders_->reflection_texture();
    }

    // 2. Spieleransicht: Himmel, Welt (undurchsichtig, dann gemischt ohne Tiefe schreiben), Lampen-Flares ohne
    //    Tiefe schreiben.
    if (view.sky && sky_ && has_track_) {
        draw_sky(device, f, view);
        stats_.sky = true;
    }
    draw_items(device, f, items_, WorldPass::Opaque, false);
    draw_items(device, f, items_, WorldPass::Blended, false);
    if (view.draw_cars) {
        view.draw_cars(device);
        device->set_render_target(saved.target);
        device->set_viewport(saved.viewport);
    }
    const std::function<void()> lamps = [&] { stats_.flares = draw_lamp_flares(device, f, b, 0); };
    if (view.flare_layer)
        view.flare_layer(lamps);
    else
        lamps();
    device->restore_state(saved);
    if (!keep_device_resources_) {
        shaders_->release_default_pool();
        reflection_valid_ = false;
    }
}

}  // namespace nfsu
