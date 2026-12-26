#include "wall_overlay.h"

#include <cstddef>

#include "gfx/native_render.h"
#include "platform/os.h"
#include "render/device.h"
#include "shaders/overlay_ps.h"
#include "shaders/overlay_vs.h"

namespace nfsu::app {

struct WallOverlay::NativeResources {
    render::Device* device = nullptr;
    uint64_t serial = 0;
    std::unique_ptr<render::Program> program;
    std::unique_ptr<render::Pipeline> pipeline;
    std::unique_ptr<render::Buffer> params;
    render::VertexLayout layout;

    explicit NativeResources(render::Device* dev) : device(dev), serial(dev->serial()) {
        layout = render::VertexLayout({{0, 0, offsetof(Vertex, x), 3, render::AttributeType::Float, false, 0},
                                       {4, 0, offsetof(Vertex, color), 4, render::AttributeType::UByteBGRA, true, 0}},
                                      {{0, sizeof(Vertex)}});
        program = gfx::make_program(*device, reinterpret_cast<const char*>(g_overlay_vs),
                                    reinterpret_cast<const char*>(g_overlay_ps), {{"a_position", 0}, {"a_color0", 4}},
                                    {{"OverlayParams", 0}});
        render::PipelineDesc pd;
        pd.program = program.get();
        pd.layout = &layout;
        pd.depth.test = true;
        pd.depth.write = true;
        pd.depth.func = render::CompareFunc::LessEqual;
        pd.cull = render::CullMode::None;
        pipeline = device->create_pipeline(pd);
        params = gfx::make_uniform_buffer(*device, 64);
    }
};

void WallOverlay::NativeResourcesDeleter::operator()(NativeResources* resources) const {
    delete resources;
}

void WallOverlay::draw_visible(GfxDevice* device, const std::vector<Vertex>& visible, const Mat4& view,
                               const Mat4& projection) const {
    if (!native_ || native_->device != device || native_->serial != device->serial())
        native_.reset(new NativeResources(device));
    const render::StateSnapshot saved = device->save_state();
    float params[16];
    gfx::upload_mat4_row(params, (view * projection).m);
    native_->params->update(0, params, sizeof(params));
    device->bind_pipeline(native_->pipeline.get());
    device->set_constant_buffer(0, native_->params.get());
    device->draw_immediate(render::PrimitiveTopology::LineList, uint32_t(visible.size()), visible.data(),
                           sizeof(Vertex));
    device->restore_state(saved);
}

}  // namespace nfsu::app
