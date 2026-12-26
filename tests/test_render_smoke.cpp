// Offscreen smoke test of the native renderer core and its OpenGL 4.1 Core backend.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "check.h"
#include "gfx/native_render.h"
#include "platform/gl_context.h"
#include "platform/os.h"
#include "platform/window.h"
#include "render/device.h"
#include "shaders/car_ps.h"
#include "shaders/car_vs.h"
#include "shaders/filter_ps.h"
#include "shaders/filter_vs.h"
#include "shaders/flat_ps.h"
#include "shaders/flat_vs.h"
#include "shaders/model1x_ps.h"
#include "shaders/model2x_ps.h"
#include "shaders/model_vs.h"
#include "shaders/overlay_ps.h"
#include "shaders/overlay_vs.h"
#include "shaders/particle_ps.h"
#include "shaders/particle_vs.h"
#include "shaders/probe_ps.h"
#include "shaders/probe_vs.h"
#include "shaders/shadow_ps.h"
#include "shaders/shadow_vs.h"
#include "shaders/sprite_ps.h"
#include "shaders/sprite_vs.h"
#include "shaders/world_ps.h"
#include "shaders/world_vs.h"
#include "shaders/worldbone_ps.h"
#include "shaders/worldbone_vs.h"
#include "shaders/worldheadlight_ps.h"
#include "shaders/worldheadlight_vs.h"
#include "shaders/worldheadlightreflect_ps.h"
#include "shaders/worldheadlightreflect_vs.h"
#include "shaders/worldreflect_ps.h"
#include "shaders/worldreflect_vs.h"

using nfsu::test::check;
using namespace nfsu::render;

namespace {

struct Vertex {
    float x, y, u, v;
};

uint8_t at(const std::vector<uint8_t>& bgra, int w, int x, int y, int channel) {
    return bgra[(size_t(y) * size_t(w) + size_t(x)) * 4 + size_t(channel)];
}

TextureDesc target_desc(Format format) {
    TextureDesc desc{64, 64, 1, format};
    desc.render_target = true;
    return desc;
}

}  // namespace

NFSU_TEST(render_gl_smoke) {
    nfsu::Window window("nfsu render smoke", 256, 256);
    void* context = nfsu::platform::gl_create_context(window.handle());
    check(context != nullptr, "OpenGL-Kontext anlegbar");
    if (!context) return;
    {
        std::unique_ptr<Device> device = create_device(false);
        const int size = window.width();
        check(device->width() == size && device->height() == window.height(), "Backbuffer of the window");

        // Clear color and backbuffer readback (BGRA bytes, row 0 top).
        check(device->begin_frame(0xFF102030u), "begin_frame");
        std::vector<uint8_t> shot;
        check(device->read_back_buffer(shot), "read_back_buffer");
        check(shot.size() == size_t(size) * size_t(window.height()) * 4u, "read_back_buffer size");
        check(at(shot, size, 0, 0, 0) == 0x30 && at(shot, size, 0, 0, 1) == 0x20 && at(shot, size, 0, 0, 2) == 0x10 &&
                  at(shot, size, 0, 0, 3) == 0xff,
              "clear color BGRA");
        check(at(shot, size, size - 1, window.height() - 1, 0) == 0x30 &&
                  at(shot, size, size - 1, window.height() - 1, 2) == 0x10,
              "clear color covers whole target");
        device->end_frame(false);

        // RGBA texture upload/readback and sampled quad.
        auto texture = device->create_texture(TextureDesc{2, 2, 1, Format::RGBA8});
        {
            TextureData data = texture->lock(0);
            check(data.bits != nullptr && data.pitch == 8, "RGBA texture lock");
            const uint8_t pixels[16] = {
                255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255,
            };
            if (data.bits) std::memcpy(data.bits, pixels, sizeof(pixels));
            texture->unlock(0);
            TextureData back = texture->lock(0, LockMode::Read);
            check(back.bits != nullptr, "RGBA texture readback lock");
            if (back.bits) check(std::memcmp(back.bits, pixels, sizeof(pixels)) == 0, "RGBA texture readback");
            texture->unlock(0);
        }

        // BGRA8 upload/readback roundtrip.
        auto bgra_texture = device->create_texture(TextureDesc{2, 1, 1, Format::BGRA8});
        {
            TextureData data = bgra_texture->lock(0);
            uint8_t* p = static_cast<uint8_t*>(data.bits);
            p[0] = 10;
            p[1] = 20;
            p[2] = 30;
            p[3] = 40;
            p[4] = 50;
            p[5] = 60;
            p[6] = 70;
            p[7] = 80;
            bgra_texture->unlock(0);
            TextureData back = bgra_texture->lock(0, LockMode::Read);
            const uint8_t* q = static_cast<const uint8_t*>(back.bits);
            check(q[0] == 10 && q[1] == 20 && q[2] == 30 && q[3] == 40 && q[4] == 50 && q[5] == 60 && q[6] == 70 &&
                      q[7] == 80,
                  "BGRA8 roundtrip");
            bgra_texture->unlock(0);
        }

        const char* vs_source = R"GLSL(
in vec2 a_pos;
in vec2 a_uv;
out vec2 v_uv;
void main() {
    gl_Position = render_pixel_to_clip(a_pos, 0.5);
    v_uv = a_uv;
}
)GLSL";
        const char* fs_source = R"GLSL(
in vec2 v_uv;
uniform sampler2D u_tex;
void main() {
    render_out(texture(u_tex, v_uv));
}
)GLSL";
        auto vs = device->create_shader(ShaderStage::Vertex, vs_source);
        auto fs = device->create_shader(ShaderStage::Fragment, fs_source);
        ProgramDesc pdesc;
        pdesc.vertex = vs.get();
        pdesc.fragment = fs.get();
        pdesc.attributes = {{"a_pos", 0}, {"a_uv", 1}};
        pdesc.uniform_blocks = {{"Material", 0}};
        auto program = device->create_program(pdesc);

        VertexLayout layout(
            {
                {0, 0, offsetof(Vertex, x), 2, AttributeType::Float, false, 0},
                {1, 0, offsetof(Vertex, u), 2, AttributeType::Float, false, 0},
            },
            {{0, sizeof(Vertex)}});
        PipelineDesc pipe_desc;
        pipe_desc.program = program.get();
        pipe_desc.layout = &layout;
        pipe_desc.depth.test = true;
        pipe_desc.depth.write = true;
        pipe_desc.depth.func = CompareFunc::Less;
        auto pipeline = device->create_pipeline(pipe_desc);

        const Vertex quad[4] = {
            {0, 0, 0, 0},
            {float(size), 0, 1, 0},
            {0, float(window.height()), 0, 1},
            {float(size), float(window.height()), 1, 1},
        };
        auto vbo = device->create_buffer(BufferDesc{sizeof(quad), BufferKind::Vertex, BufferUsage::Static, false});
        vbo->update(0, quad, sizeof(quad));

        SamplerDesc sampler;
        sampler.address_u = sampler.address_v = AddressMode::Clamp;
        sampler.min_filter = sampler.mag_filter = Filter::Point;

        check(device->begin_frame(0xFF000000u), "begin_frame draw");
        device->bind_pipeline(pipeline.get());
        device->set_vertex_buffer(0, vbo.get(), 0, sizeof(Vertex));
        device->set_texture(0, texture.get(), sampler);
        auto query = device->create_query();
        query->begin();
        device->draw(PrimitiveTopology::TriangleStrip, 0, 4);
        query->end();
        check(query->result() > 0, "occlusion query reports fragments");
        check(device->read_back_buffer(shot), "read_back_buffer draw");
        check(at(shot, size, 0, 0, 0) == 0 && at(shot, size, 0, 0, 1) == 0 && at(shot, size, 0, 0, 2) == 255,
              "top-left red");
        check(at(shot, size, size - 1, 0, 0) == 0 && at(shot, size, size - 1, 0, 1) == 255 &&
                  at(shot, size, size - 1, 0, 2) == 0,
              "top-right green");
        check(at(shot, size, 0, window.height() - 1, 0) == 255 && at(shot, size, 0, window.height() - 1, 1) == 0 &&
                  at(shot, size, 0, window.height() - 1, 2) == 0,
              "bottom-left blue");
        check(at(shot, size, size - 1, window.height() - 1, 0) == 255 &&
                  at(shot, size, size - 1, window.height() - 1, 1) == 255 &&
                  at(shot, size, size - 1, window.height() - 1, 2) == 255,
              "bottom-right white");
        device->end_frame(false);

        // Render target: 64x64 color + D24S8 depth, clear, immediate quad, texture readback.
        auto rt_color = device->create_texture(target_desc(Format::RGBA8));
        auto rt_depth = device->create_texture(target_desc(Format::Depth24Stencil8));
        auto rt = device->create_render_target(rt_color.get(), 0, rt_depth.get());
        check(rt->width() == 64 && rt->height() == 64, "render target size");
        check(rt->color_texture() == rt_color.get(), "render target color texture");

        const StateSnapshot saved = device->save_state();
        device->set_render_target(rt.get());
        device->set_viewport({0, 0, 64, 64});
        device->clear(ClearPlanes::ColorDepth, 0xFF00FF00u);
        device->bind_pipeline(pipeline.get());
        device->set_texture(0, texture.get(), sampler);
        const Vertex small[4] = {
            {0, 0, 0, 0},
            {64, 0, 1, 0},
            {0, 64, 0, 1},
            {64, 64, 1, 1},
        };
        device->draw_immediate(PrimitiveTopology::TriangleStrip, 4, small, sizeof(Vertex));
        {
            TextureData data = rt_color->lock(0, LockMode::Read);
            check(data.bits != nullptr, "render target readback lock");
            if (const uint8_t* p = static_cast<const uint8_t*>(data.bits)) {
                check(p[0] == 255 && p[1] == 0 && p[2] == 0 && p[3] == 255, "render target top-left red");
                const uint8_t* br = p + (63 * 64 + 63) * 4;
                check(br[0] == 255 && br[1] == 255 && br[2] == 255 && br[3] == 255, "render target bottom-right white");
            }
            rt_color->unlock(0);
        }
        device->restore_state(saved);
        check(device->current_target() == device->back_buffer_target(), "restore target");
        check(device->viewport().width == size && device->viewport().height == window.height(), "restore viewport");

        // Resources may be released while still cached in the device shadow or an active state
        // snapshot. Restoring must not dereference the freed objects.
        {
            const StateSnapshot active = device->save_state();
            auto transient_texture = device->create_texture(TextureDesc{2, 2, 1, Format::RGBA8});
            device->set_texture(0, transient_texture.get(), sampler);
            const StateSnapshot with_texture = device->save_state();
            transient_texture.reset();
            device->restore_state(with_texture);

            auto transient_buffer =
                device->create_buffer(BufferDesc{16, BufferKind::Uniform, BufferUsage::Dynamic, false});
            device->set_constant_buffer(0, transient_buffer.get());
            const StateSnapshot with_buffer = device->save_state();
            transient_buffer.reset();
            device->restore_state(with_buffer);

            auto transient_pipeline = device->create_pipeline(pipe_desc);
            device->bind_pipeline(transient_pipeline.get());
            const StateSnapshot with_pipeline = device->save_state();
            transient_pipeline.reset();
            device->restore_state(with_pipeline);

            device->restore_state(active);
        }
    }
    nfsu::platform::gl_destroy_context(context);
}

// Compiles and links every native GLSL shader pair with the interface bindings the game uses, so a
// syntax or interface regression in shaders/gl/*.glsl fails here instead of at runtime.
NFSU_TEST(render_gl_shaders_compile) {
    nfsu::Window window("nfsu shader compile", 64, 64);
    void* context = nfsu::platform::gl_create_context(window.handle());
    check(context != nullptr, "OpenGL context for shaders");
    if (!context) return;
    {
        std::unique_ptr<Device> device = create_device(false);
        const std::initializer_list<AttributeBinding> world_attrs = {
            {"a_position", 0}, {"a_blendweight", 1}, {"a_blendindices", 2},
            {"a_normal", 3},   {"a_color0", 4},      {"a_texcoord0", 6},
        };
        const std::initializer_list<AttributeBinding> car_attrs = {
            {"a_position", 0}, {"a_normal", 3}, {"a_texcoord0", 6}};
        const std::initializer_list<AttributeBinding> filter_attrs = {
            {"a_position", 0}, {"a_texcoord0", 6}, {"a_texcoord1", 7}, {"a_texcoord2", 8}, {"a_texcoord3", 9}};
        const std::initializer_list<AttributeBinding> sprite_attrs = {
            {"a_position", 0}, {"a_color0", 4}, {"a_texcoord0", 6}};
        auto compile =
            [&](const char* name, const BYTE* vs, const BYTE* ps, std::initializer_list<AttributeBinding> attrs,
                std::initializer_list<UniformBlockBinding> blocks, std::initializer_list<SamplerBinding> samplers) {
                try {
                    auto program = nfsu::gfx::make_program(*device, reinterpret_cast<const char*>(vs),
                                                           reinterpret_cast<const char*>(ps), attrs, blocks, samplers);
                    check(program != nullptr, std::string("shader program ") + name);
                } catch (const std::exception& e) {
                    check(false, std::string("shader program ") + name + ": " + e.what());
                }
            };
        compile("world", g_world_vs, g_world_ps, world_attrs, {{"WorldTransform", 0}}, {{"s0", 0}});
        compile("worldreflect", g_worldreflect_vs, g_worldreflect_ps, world_attrs, {{"WorldTransform", 0}},
                {{"s0", 0}, {"s1", 1}});
        compile("worldheadlight", g_worldheadlight_vs, g_worldheadlight_ps, world_attrs, {{"HeadlightTransform", 0}},
                {{"s0", 0}, {"s1", 1}, {"s2", 2}});
        compile("worldheadlightreflect", g_worldheadlightreflect_vs, g_worldheadlightreflect_ps, world_attrs,
                {{"HeadlightTransform", 0}}, {{"s0", 0}, {"s1", 1}, {"s2", 2}, {"s3", 3}});
        compile("worldbone", g_worldbone_vs, g_worldbone_ps, world_attrs, {{"BoneParams", 0}}, {{"s0", 0}});
        compile("car", g_car_vs, g_car_ps, car_attrs, {{"CarParams", 0}}, {{"s0", 0}, {"s1", 1}});
        compile("filter", g_filter_vs, g_filter_ps, filter_attrs, {{"FilterParams", 0}},
                {{"s0", 0}, {"s1", 1}, {"s2", 2}, {"s3", 3}});
        compile("particle", g_particle_vs, g_particle_ps, sprite_attrs, {{"ViewProj", 0}}, {{"s0", 0}});
        compile("flat", g_flat_vs, g_flat_ps, sprite_attrs, {{"ViewProj", 0}}, {{"s0", 0}});
        compile("model2x", g_model_vs, g_model2x_ps, world_attrs, {{"ModelTransform", 0}}, {{"s0", 0}});
        compile("model1x", g_model_vs, g_model1x_ps, world_attrs, {{"ModelTransform", 0}}, {{"s0", 0}});
        compile("probe", g_probe_vs, g_probe_ps, {{"a_position", 0}}, {{"ProbeTransform", 0}}, {});
        compile("sprite", g_sprite_vs, g_sprite_ps, sprite_attrs, {{"SpriteParams", 0}}, {{"s0", 0}});
        compile("shadow", g_shadow_vs, g_shadow_ps, {{"a_position", 0}, {"a_color0", 4}, {"a_texcoord0", 6}},
                {{"ShadowTransform", 0}}, {{"s0", 0}});
        compile("overlay", g_overlay_vs, g_overlay_ps, {{"a_position", 0}, {"a_color0", 4}}, {{"OverlayParams", 0}},
                {});
    }
    nfsu::platform::gl_destroy_context(context);
}
