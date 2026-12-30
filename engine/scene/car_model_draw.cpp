#include "scene/car_model.h"

#include <memory>
#include <unordered_map>

#include "gfx/draw_helpers.h"
#include "gfx/texture_cache.h"
#include "platform/os.h"
#include "scene/car_model_detail.h"
#include "shaders/shadow_ps.h"
#include "shaders/shadow_vs.h"

namespace nfsu {
namespace {

struct CarShadowResources {
    render::Device* device = nullptr;
    std::unique_ptr<render::Program> program;
    std::unique_ptr<render::Buffer> params;
    render::VertexLayout layout;
    std::unique_ptr<render::Pipeline> normal_pipeline;
    std::unique_ptr<render::Pipeline> additive_pipeline;

    explicit CarShadowResources(render::Device& dev)
        : device(&dev),
          program(gfx::make_program(
              dev, g_shadow_vs, g_shadow_ps,
              {{{"a_position", 0}, {"a_color0", 4}, {"a_texcoord0", 6}}, {{"ShadowTransform", 0}}, {{"s0", 0}}})),
          params(gfx::make_uniform_buffer(dev, 64)),
          layout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                  {4, 0, 12, 4, render::AttributeType::UByteBGRA, true, 0},
                  {6, 0, 16, 2, render::AttributeType::Float, false, 0}},
                 {{0, 24}}) {
        for (int i = 0; i < 2; ++i) {
            render::PipelineDesc pd;
            pd.program = program.get();
            pd.layout = &layout;
            pd.depth.test = true;
            pd.depth.write = false;
            pd.depth.func = render::CompareFunc::LessEqual;
            pd.blend.enabled = true;
            pd.blend.src = render::BlendFactor::SrcAlpha;
            pd.blend.dst = i == 0 ? render::BlendFactor::InvSrcAlpha : render::BlendFactor::One;
            pd.cull = render::CullMode::None;
            auto pipe = dev.create_pipeline(pd);
            if (i == 0)
                normal_pipeline = std::move(pipe);
            else
                additive_pipeline = std::move(pipe);
        }
    }
};

std::unordered_map<uint64_t, std::unique_ptr<CarShadowResources>>& shadow_cache() {
    static std::unordered_map<uint64_t, std::unique_ptr<CarShadowResources>> cache;
    return cache;
}

CarShadowResources& shadow_resources(render::Device* device) {
    auto& cache = shadow_cache();
    auto& slot = cache[device->serial()];
    if (!slot) slot = std::make_unique<CarShadowResources>(*device);
    return *slot;
}

void release_shadow_resources(const render::Device* device) {
    shadow_cache().erase(device->serial());
}

const bool shadow_cleanup_registered = (gfx::register_device_cleanup(release_shadow_resources), true);
}  // namespace

using car_model_detail::ShadowVertex;

void CarModel::draw_shadow_batch(GfxDevice* device, const TextureCache& textures, const CarScene& scene,
                                 ShadowVertex* v, const uint16_t* idx, bool shadow, bool neon, float up, uint32_t hash,
                                 const ShadowVertex* ramp, uint32_t ramp_vertices, const uint16_t* ramp_idx,
                                 uint32_t ramp_indices, uint32_t ramp_hash) const {
    const float lift = 0.0f;
    const render::StateSnapshot saved = device->save_state();
    CarShadowResources& res = shadow_resources(device);
    float params[16];
    gfx::upload_mat4_row(params, (scene.view * scene.projection).m);
    res.params->update(0, params, sizeof(params));
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear, render::MipFilter::Linear);
    auto issue = [&](const ShadowVertex* vertices, uint32_t vertex_count, render::Texture* texture,
                     const uint16_t* indices, uint32_t index_count, bool additive) {
        device->bind_pipeline(additive ? res.additive_pipeline.get() : res.normal_pipeline.get());
        device->set_constant_buffer(0, res.params.get());
        device->set_texture(0, texture, sampler);
        device->draw_indexed_immediate(render::PrimitiveTopology::TriangleList, vertex_count, vertices,
                                       sizeof(ShadowVertex), indices, index_count, false);
    };
    if (ramp && ramp_vertices > 0 && ramp_indices > 0 && textures.drawable(ramp_hash))
        issue(ramp, ramp_vertices, textures.find(ramp_hash), ramp_idx, ramp_indices, false);
    if (shadow) issue(v, 16, textures.find(hash), idx, 54, false);
    const uint32_t glow = neon ? car_neon_argb(neon_, scene.time, up * (1.0f - lift)) : 0;
    if (glow >> 24) {
        for (int i = 0; i < 16; ++i) v[i].color = glow;
        issue(v, 16, textures.find(neon_.texture), idx, 54, neon_.additive);
    }
    device->restore_state(saved);
}

}  // namespace nfsu
