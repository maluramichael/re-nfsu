#include "scene/car_model.h"

#include <memory>
#include <unordered_map>

#include "gfx/native_render.h"
#include "gfx/texture_cache.h"
#include "platform/os.h"
#include "scene/car_model_detail.h"
#include "shaders/shadow_ps.h"
#include "shaders/shadow_vs.h"

namespace nfsu {
namespace {

struct CarShadowNativeResources {
    render::Device* device = nullptr;
    std::unique_ptr<render::Program> program;
    std::unique_ptr<render::Buffer> params;
    render::VertexLayout layout;
    std::unique_ptr<render::Pipeline> normal_pipeline;
    std::unique_ptr<render::Pipeline> additive_pipeline;

    CarShadowNativeResources(render::Device& dev, bool)
        : device(&dev),
          program(gfx::make_program(
              dev, reinterpret_cast<const char*>(g_shadow_vs), reinterpret_cast<const char*>(g_shadow_ps),
              {{"a_position", 0}, {"a_color0", 4}, {"a_texcoord0", 6}}, {{"ShadowTransform", 0}}, {{"s0", 0}})),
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

std::unordered_map<uint64_t, CarShadowNativeResources*>& shadow_cache() {
    static std::unordered_map<uint64_t, CarShadowNativeResources*> cache;
    return cache;
}

CarShadowNativeResources& shadow_resources(render::Device* device) {
    auto& cache = shadow_cache();
    auto& slot = cache[device->serial()];
    if (!slot) slot = new CarShadowNativeResources(*device, true);
    return *slot;
}

void release_shadow_resources(const render::Device* device) {
    auto& cache = shadow_cache();
    if (auto it = cache.find(device->serial()); it != cache.end()) {
        delete it->second;
        cache.erase(it);
    }
}

const bool shadow_cleanup_registered = (gfx::register_device_cleanup(release_shadow_resources), true);
}  // namespace

using car_model_detail::ShadowVertex;

void CarModel::draw_shadow_batch(GfxDevice* device, const TextureCache& textures, const CarScene& scene,
                                 ShadowVertex* v, const uint16_t* idx, bool shadow, bool neon, float up,
                                 uint32_t hash) const {
    const float lift = 0.0f;
    const render::StateSnapshot saved = device->save_state();
    CarShadowNativeResources& res = shadow_resources(device);
    float params[16];
    gfx::upload_mat4_row(params, (scene.view * scene.projection).m);
    res.params->update(0, params, sizeof(params));
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear, render::MipFilter::Linear);
    auto issue = [&](const ShadowVertex* vertices, render::Texture* texture, bool additive) {
        device->bind_pipeline(additive ? res.additive_pipeline.get() : res.normal_pipeline.get());
        device->set_constant_buffer(0, res.params.get());
        device->set_texture(0, texture, sampler);
        device->draw_indexed_immediate(render::PrimitiveTopology::TriangleList, 16, vertices, sizeof(ShadowVertex), idx,
                                       54, false);
    };
    if (shadow) issue(v, textures.find(hash), false);
    const uint32_t glow = neon ? car_neon_argb(neon_, scene.time, up * (1.0f - lift)) : 0;
    if (glow >> 24) {
        for (int i = 0; i < 16; ++i) v[i].color = glow;
        issue(v, textures.find(neon_.texture), neon_.additive);
    }
    device->restore_state(saved);
}

}  // namespace nfsu
