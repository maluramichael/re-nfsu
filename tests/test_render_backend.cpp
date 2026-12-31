// What every backend of the renderer has to keep to (engine/render/device.h). The same cases run against Direct3D 9 and
// OpenGL, each in a window that is never shown. A new backend is right when they pass.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "backend_device.h"
#include "check.h"
#include "core/background.h"
#include "gfx/draw_helpers.h"
#include "gfx/sprite.h"
#include "platform/window.h"
#include "render/device.h"
#include "shaders/car_ps.h"
#include "shaders/car_vs.h"
#include "shaders/carsmooth_ps.h"
#include "shaders/carsmooth_vs.h"
#include "shaders/filter_ps.h"
#include "shaders/filter_vs.h"
#include "shaders/flat_ps.h"
#include "shaders/flat_vs.h"
#include "shaders/glowbright_ps.h"
#include "shaders/glowcompose_ps.h"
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
using nfsu::gfx::SpriteMode;
using nfsu::gfx::SpriteRenderer;
using nfsu::gfx::SpriteVertex;

namespace {

constexpr int kSize = 64;
constexpr bool kOpaque = false, kBlended = true, kHidden = false;
constexpr uint32_t kRed = 0xffff0000u, kGreen = 0xff00ff00u, kBlue = 0xff0000ffu, kWhite = 0xffffffffu,
                   kBlack = 0xff000000u;

std::unique_ptr<Texture> make_target_texture(Device& device, Format format, int size = kSize) {
    TextureDesc desc{uint32_t(size), uint32_t(size), 1, format};
    desc.render_target = true;
    return device.create_texture(desc);
}

std::unique_ptr<Texture> make_texture(Device& device, uint32_t size, const std::vector<uint32_t>& argb) {
    auto texture = device.create_texture(TextureDesc{size, size, 1, Format::BGRA8});
    const TextureData data = texture->lock();
    for (uint32_t y = 0; data.bits && y < size; ++y)
        std::memcpy(static_cast<uint8_t*>(data.bits) + size_t(y) * size_t(data.pitch), &argb[size_t(y) * size],
                    size_t(size) * 4);
    texture->unlock();
    return texture;
}

// A target of 64 x 64 with depth, and its pixels. Everything is drawn here: the hidden window of the test may be larger
// than asked for.
struct Canvas {
    explicit Canvas(Device& d)
        : device(d),
          color(make_target_texture(d, Format::BGRA8)),
          depth(make_target_texture(d, Format::Depth24Stencil8)),
          target(d.create_render_target(color.get(), 0, depth.get())) {}

    void start(uint32_t argb = kBlack) const {
        device.set_render_target(target.get());
        device.clear(ClearPlanes::All, argb);
    }
    // The pixels as 0xAARRGGBB, rows from the top.
    std::vector<uint32_t> pixels() const {
        std::vector<uint32_t> out(size_t(kSize) * kSize);
        const TextureData data = color->lock(0, LockMode::Read);
        check(data.bits != nullptr, "render target can be read");
        for (int y = 0; data.bits && y < kSize; ++y)
            std::memcpy(&out[size_t(y) * kSize],
                        static_cast<const uint8_t*>(data.bits) + size_t(y) * size_t(data.pitch), size_t(kSize) * 4);
        color->unlock();
        return out;
    }

    Device& device;
    std::unique_ptr<Texture> color, depth;
    std::unique_ptr<RenderTarget> target;
};

uint32_t at(const std::vector<uint32_t>& pixels, int x, int y) {
    return pixels[size_t(y) * kSize + size_t(x)];
}

std::string hex(uint32_t v) {
    constexpr char kDigits[] = "0123456789abcdef";
    std::string s;
    for (int shift = 28; shift >= 0; shift -= 4) s += kDigits[(v >> shift) & 15];
    return s;
}

struct PixelAt {
    int x, y;
};

// Every channel within one step: the backends round blending differently.
void check_pixel(const std::vector<uint32_t>& pixels, PixelAt where, uint32_t want, const std::string& what) {
    const uint32_t got = at(pixels, where.x, where.y);
    bool same = true;
    for (int shift = 0; shift < 32; shift += 8)
        same = same && std::abs(int((got >> shift) & 255) - int((want >> shift) & 255)) <= 1;
    check(same, what + ": " + hex(got) + " at " + std::to_string(where.x) + "," + std::to_string(where.y) + ", want " +
                    hex(want));
}

using SpriteQuad = std::array<SpriteVertex, 4>;

struct PixelBox {
    float x0, y0, x1, y1;
};

// The pixels of the box as a strip. Pixel centres are whole numbers, as in Direct3D 9.
SpriteQuad quad(const PixelBox& box, uint32_t color) {
    const float x0 = box.x0 - 0.5f, y0 = box.y0 - 0.5f, x1 = box.x1 - 0.5f, y1 = box.y1 - 0.5f;
    return {{{x0, y0, 0, 1, color, 0, 0},
             {x1, y0, 0, 1, color, 1, 0},
             {x0, y1, 0, 1, color, 0, 1},
             {x1, y1, 0, 1, color, 1, 1}}};
}

const SamplerDesc& point() {
    static const SamplerDesc sampler = nfsu::gfx::clamp_sampler(Filter::Point);
    return sampler;
}

// A vertex of shaders/flat and shaders/world, drawn with a matrix.
struct FlatVertex {
    float x, y, z;
    uint32_t color;
    float u, v;
};

VertexLayout flat_layout() {
    return VertexLayout({{0, 0, 0, 3, AttributeType::Float, false, 0},
                         {4, 0, 12, 4, AttributeType::UByteBGRA, true, 0},
                         {6, 0, 16, 2, AttributeType::Float, false, 0}},
                        {{0, sizeof(FlatVertex)}});
}

std::unique_ptr<Program> flat_program(Device& device) {
    return nfsu::gfx::make_program(
        device, g_flat_vs, g_flat_ps,
        {{{"a_position", 0}, {"a_color0", 4}, {"a_texcoord0", 6}}, {{"ViewProj", 0}}, {{"s0", 0}}});
}

// The whole target, clockwise on the screen.
std::array<FlatVertex, 4> full_quad(uint32_t color, float z = 0) {
    return {{{-1, 1, z, color, 0, 0}, {1, 1, z, color, 1, 0}, {-1, -1, z, color, 0, 1}, {1, -1, z, color, 1, 1}}};
}

constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

template <class Case>
void with_backend(Backend backend, const Case& run) {
    const nfsu::Window window("nfsu render backend", 256, 256, kHidden);
    const std::unique_ptr<Device> device =
        nfsu::test::backend_device({window.handle(), window.width(), window.height(), backend});
    check(device->begin_frame(kBlack), "frame starts");
    run(*device);
    device->end_frame(false);
    nfsu::gfx::notify_device_destroyed(device.get());
}

// Runs the case inside a frame, once with every backend.
template <class Case>
void with_device(const Case& run) {
    nfsu::set_background_mode();
    for (const Backend backend : built_backends()) with_backend(backend, run);
}

}  // namespace

NFSU_TEST(renderer_startup_report) {
    nfsu::set_background_mode();
    const BuiltBackends built = built_backends();
    const nfsu::Window window("nfsu renderer startup", 64, 64, kHidden);
    const DeviceDesc desc{window.handle(), window.width(), window.height(), Backend::Auto};
    DeviceStartup report;
    const std::unique_ptr<Device> device = create_device(desc, &report);
    check(report.requested == Backend::Auto && report.preferred == default_backend() &&
              report.used == device->backend() && !report.fell_back && report.reason.empty(),
          "default built renderer starts without fallback");
    nfsu::gfx::notify_device_destroyed(device.get());
    for (const Backend missing : {Backend::Direct3D9, Backend::OpenGl}) {
        if (backend_built(missing)) continue;
        DeviceDesc request = desc;
        request.backend = missing;
        DeviceStartup fallback;
        const std::unique_ptr<Device> fallback_device = create_device(request, &fallback);
        check(fallback.fell_back && fallback.requested == missing && fallback.preferred == missing &&
                  fallback.used == fallback_device->backend() && fallback.used == default_backend() &&
                  !fallback.reason.empty(),
              std::string("unbuilt ") + backend_name(missing) + " falls back to the built default");
        nfsu::gfx::notify_device_destroyed(fallback_device.get());
    }
    check(built.count > 0, "a backend is built in");
}

NFSU_TEST(render_back_buffer) {
    with_device([](Device& device) {
        const int w = device.width(), h = device.height();
        check(device.current_target() == device.back_buffer_target() && device.viewport().width == w &&
                  device.viewport().height == h,
              "a frame starts with the whole back buffer");
        device.end_frame(false);
        check(device.begin_frame(0xff102030u), "second frame");
        std::vector<uint8_t> shot;
        check(device.read_back_buffer(shot) && shot.size() == size_t(w) * size_t(h) * 4, "back buffer can be read");
        const size_t last = shot.size() - 4;
        for (const size_t i : {size_t(0), last})
            check(shot[i] == 0x30 && shot[i + 1] == 0x20 && shot[i + 2] == 0x10, "clear colour as B, G, R");
    });
}

NFSU_TEST(render_targets) {
    with_device([](Device& device) {
        const Canvas canvas(device);
        check(canvas.target->width() == kSize && canvas.target->color_texture() == canvas.color.get(), "target");
        const StateSnapshot saved = device.save_state();
        device.set_viewport({10, 20, 30, 40});
        device.set_render_target(canvas.target.get());
        const Viewport vp = device.viewport();
        check(vp.x == 0 && vp.y == 0 && vp.width == kSize && vp.height == kSize, "a new target sets the viewport");

        device.set_viewport({8, 8, 16, 16});
        device.clear(ClearPlanes::ColorDepth, kGreen);
        check(device.viewport().x == 8, "clear keeps the viewport");
        auto p = canvas.pixels();
        check_pixel(p, {0, 0}, kGreen, "clear covers the whole target");
        check_pixel(p, {63, 63}, kGreen, "clear covers the whole target");

        device.set_scissor_enabled(true);
        device.set_scissor(4, 8, 12, 16);
        device.clear(ClearPlanes::Color, kRed);
        device.set_scissor_enabled(false);
        p = canvas.pixels();
        check_pixel(p, {4, 8}, kRed, "scissor, first pixel");
        check_pixel(p, {15, 23}, kRed, "scissor, last pixel");
        check_pixel(p, {3, 8}, kGreen, "left of the scissor");
        check_pixel(p, {16, 23}, kGreen, "right of the scissor");

        const auto half = make_target_texture(device, Format::BGRX8, 32);
        const auto half_target = device.create_render_target(half.get());
        device.copy_scaled(canvas.target.get(), {4, 8, 8, 8}, half_target.get());
        const TextureData data = half->lock(0, LockMode::Read);
        uint32_t middle = 0;  // away from the edge, where the filter may take in the neighbours of the part
        if (data.bits) std::memcpy(&middle, static_cast<const uint8_t*>(data.bits) + 16 * size_t(data.pitch) + 64, 4);
        check((middle & 0xffffffu) == 0xff0000u, "scaled copy of a part");
        half->unlock();

        device.restore_state(saved);
        check(device.current_target() == device.back_buffer_target(), "restore brings the target back");
        check(device.viewport().width == saved.viewport.width, "restore brings the viewport back");
    });
}

// A slanted edge: with several samples per pixel some pixels on it are between the two colours.
NFSU_TEST(render_multisampling) {
    with_device([](Device& device) {
        check(device.look() == Look::Original, "the original look unless asked for");
        const uint32_t samples = device.max_samples(Format::BGRA8);
        if (samples < 4) return;
        const auto depth = device.create_texture(target_desc(kSize, kSize, Format::Depth24Stencil8, samples));
        const auto color = device.create_texture(target_desc(kSize, kSize, Format::BGRA8, samples));
        const auto target = device.create_render_target(color.get(), 0, depth.get());
        check(!color->lock(0, LockMode::Read).bits, "samples cannot be read one by one");
        device.set_render_target(target.get());
        device.clear(ClearPlanes::ColorDepth, kBlack);
        const auto white = make_texture(device, 1, {kWhite});
        SpriteRenderer sprite(device, kOpaque, SpriteMode::Modulate);
        const SpriteVertex triangle[3] = {
            {0, 0, 0, 1, kWhite, 0, 0}, {float(kSize), 0, 0, 1, kWhite, 0, 0}, {0, 20, 0, 1, kWhite, 0, 0}};
        sprite.draw(white.get(), point(), {triangle, 3, PrimitiveTopology::TriangleList});
        const Canvas canvas(device);
        device.copy_scaled(target.get(), {0, 0, kSize, kSize}, canvas.target.get());
        const auto p = canvas.pixels();
        int between = 0;
        for (const uint32_t argb : p) between += (argb & 0xffu) > 0 && (argb & 0xffu) < 0xffu ? 1 : 0;
        check_pixel(p, {2, 2}, kWhite, "inside");
        check_pixel(p, {60, 60}, kBlack, "outside");
        check(between > kSize / 2, "the edge is smooth");
    });
}

NFSU_TEST(render_textures_and_sprites) {
    with_device([](Device& device) {
        const Canvas canvas(device);
        const auto corners = make_texture(device, 2, {kRed, kGreen, kBlue, 0x80ffffffu});
        const TextureData back = corners->lock(0, LockMode::Read);
        check(back.bits && *static_cast<const uint32_t*>(back.bits) == kRed, "texture can be read back");
        corners->unlock();

        SpriteRenderer copy(device, kOpaque, SpriteMode::Texture), twice(device, kOpaque, SpriteMode::Modulate2x),
            blend(device, kBlended, SpriteMode::Modulate);
        canvas.start();
        copy.draw(corners.get(), point(),
                  {quad({8, 8, 24, 24}, 0xff808080u).data(), 4, PrimitiveTopology::TriangleStrip});
        auto p = canvas.pixels();
        check_pixel(p, {8, 8}, kRed, "first pixel of a quad");
        check_pixel(p, {23, 8}, kGreen, "last pixel of the row");
        check_pixel(p, {8, 23}, kBlue, "last row");
        check_pixel(p, {15, 15}, kRed, "texel border in the middle");
        check_pixel(p, {16, 16}, 0x80ffffffu, "texel border in the middle");
        check_pixel(p, {7, 8}, kBlack, "nothing left of it");
        check_pixel(p, {24, 23}, kBlack, "nothing right of it");

        const auto white = make_texture(device, 1, {kWhite});
        canvas.start(kBlue);
        twice.draw(white.get(), point(), {quad({0, 0, 8, 8}, 0xff204060u).data(), 4, PrimitiveTopology::TriangleStrip});
        blend.draw(white.get(), point(),
                   {quad({8, 0, 16, 8}, 0x80ff0000u).data(), 4, PrimitiveTopology::TriangleStrip});
        p = canvas.pixels();
        check_pixel(p, {0, 0}, 0xff4080c0u, "colour doubled");
        check((at(p, 8, 0) & 0xffffffu) == 0x80007fu || (at(p, 8, 0) & 0xffffffu) == 0x80007eu, "half red on blue");

        // The alpha of X8 textures is 1.
        const auto opaque = device.create_texture(TextureDesc{1, 1, 1, Format::BGRX8});
        const TextureData data = opaque->lock();
        if (data.bits) *static_cast<uint32_t*>(data.bits) = 0x0000ff00u;
        opaque->unlock();
        canvas.start();
        blend.draw(opaque.get(), point(), {quad({0, 0, 8, 8}, kWhite).data(), 4, PrimitiveTopology::TriangleStrip});
        check((at(canvas.pixels(), 0, 0) & 0xffffffu) == 0x00ff00u, "X8R8G8B8 is opaque");

        // One DXT1 block: both colours green, every texel the first one.
        const auto dxt = device.create_texture(TextureDesc{4, 4, 1, Format::DXT1});
        const TextureData block = dxt->lock();
        const uint8_t green[8] = {0xe0, 0x07, 0xe0, 0x07, 0, 0, 0, 0};
        if (block.bits) std::memcpy(block.bits, green, sizeof(green));
        dxt->unlock();
        copy.draw(dxt.get(), point(), {quad({0, 0, 8, 8}, kWhite).data(), 4, PrimitiveTopology::TriangleStrip});
        check_pixel(canvas.pixels(), {4, 4}, kGreen, "DXT1");
    });
}

// Draws the whole target with one state after the other.
struct StatePainter {
    explicit StatePainter(Device& d)
        : device(d),
          canvas(d),
          white(make_texture(d, 1, {kWhite})),
          program(flat_program(d)),
          layout(flat_layout()),
          params(nfsu::gfx::make_uniform_buffer(d, sizeof(kIdentity))) {
        params->update(0, kIdentity, sizeof(kIdentity));
    }
    void draw(PipelineDesc desc, uint32_t color, float z = 0) {
        desc.program = program.get();
        desc.layout = &layout;
        const auto pipeline = device.create_pipeline(desc);
        device.bind_pipeline(pipeline.get());
        device.set_constant_buffer(0, params.get());
        device.set_texture(0, white.get(), point());
        const auto v = full_quad(color, z);
        device.draw_immediate(PrimitiveTopology::TriangleStrip, 4, v.data(), sizeof(FlatVertex));
    }
    uint32_t result() const { return at(canvas.pixels(), 32, 32); }

    Device& device;
    Canvas canvas;
    std::unique_ptr<Texture> white;
    std::unique_ptr<Program> program;
    VertexLayout layout;
    std::unique_ptr<nfsu::render::Buffer> params;
};

NFSU_TEST(render_depth_and_culling) {
    with_device([](Device& device) {
        StatePainter paint(device);
        PipelineDesc depth;
        depth.depth = {true, true, CompareFunc::LessEqual};
        paint.canvas.start();
        paint.draw(depth, kRed, 0.5f);
        paint.draw(depth, kGreen, 0.75f);
        check(paint.result() == kRed, "farther is hidden");
        paint.draw(depth, kBlue, 0.25f);
        const auto p = paint.canvas.pixels();
        check(at(p, 32, 32) == kBlue, "nearer is drawn");
        check(at(p, 0, 0) == kBlue && at(p, 63, 63) == kBlue, "-1..1 is the whole target");

        PipelineDesc cull;
        cull.cull = CullMode::Back;
        paint.canvas.start();
        paint.draw(cull, kRed);
        check(paint.result() == kRed, "clockwise on the screen is the front");
        cull.cull = CullMode::Front;
        paint.draw(cull, kGreen);
        check(paint.result() == kRed, "the front is culled");
    });
}

NFSU_TEST(render_alpha_test_and_blending) {
    with_device([](Device& device) {
        StatePainter paint(device);
        PipelineDesc alpha;
        alpha.alpha_test = true;
        alpha.alpha_func = CompareFunc::GreaterEqual;
        alpha.alpha_ref = 0xaa / 255.0f;
        paint.canvas.start();
        paint.draw(alpha, 0xa900ff00u);
        check(paint.result() == kBlack, "alpha test: one below the limit");
        paint.draw(alpha, 0xaa00ff00u);
        check(paint.result() == 0xaa00ff00u, "alpha test: the limit");

        PipelineDesc add;
        add.blend = {true, BlendFactor::One, BlendFactor::One};
        paint.canvas.start(kRed);
        paint.draw(add, 0x0000ff00u);
        check((paint.result() & 0xffffffu) == 0xffff00u, "additive");
        PipelineDesc fade;
        fade.blend = {true, BlendFactor::Zero, BlendFactor::BlendFactor};
        paint.canvas.start(kWhite);
        device.set_blend_color(0x82 / 255.0f, 0x96 / 255.0f, 0xb4 / 255.0f, 0);
        paint.draw(fade, kWhite);
        check_pixel(paint.canvas.pixels(), {32, 32}, 0x008296b4u, "blend factor");

        PipelineDesc mask;
        mask.color_mask = {false, true, false, false};
        paint.canvas.start(kRed);
        paint.draw(mask, 0x00ffffffu);
        check(paint.result() == 0xffffff00u, "colour mask");
        paint.canvas.start(kBlue);
        check(paint.result() == kBlue, "clear ignores the mask");
    });
}

// Base vertex, 16 bit indices, instances with their own matrix, and a query that counts the pixels.
NFSU_TEST(render_instances) {
    with_device([](Device& device) {
        struct Block {
            float shift[4];
            float clip[8][16];
        };
        const Canvas canvas(device);
        const auto white = make_texture(device, 1, {kWhite});
        const auto program = nfsu::gfx::make_program(
            device, g_world_vs, g_world_ps,
            {{{"a_position", 0}, {"a_color0", 4}, {"a_texcoord0", 6}},
             {{"WorldTransform", 0, {{offsetof(Block, clip), 0, 4, 64}, {offsetof(Block, shift), 4, 1}}}},
             {{"s0", 0}}});
        VertexLayout layout = flat_layout();
        PipelineDesc desc;
        desc.program = program.get();
        desc.layout = &layout;
        const auto pipeline = device.create_pipeline(desc);

        // Two quads in one buffer, the second one is drawn through the base vertex. 0x80 is full light.
        std::vector<FlatVertex> vertices;
        for (const uint32_t color : {kWhite, 0xff800000u})
            for (const FlatVertex& v : full_quad(color)) vertices.push_back(v);
        const uint16_t indices[9] = {0, 0, 0, 0, 1, 2, 2, 1, 3};
        const auto vb = device.create_buffer({uint32_t(vertices.size() * sizeof(FlatVertex)), BufferKind::Vertex});
        vb->update(0, vertices.data(), vb->size());
        const auto ib = device.create_buffer({sizeof(indices), BufferKind::Index});
        ib->update(0, indices, sizeof(indices));

        // Instance 0 fills the upper left quarter, instance 1 the lower right one.
        const uint32_t step = (uint32_t(sizeof(Block)) + device.uniform_buffer_alignment() - 1) /
                              device.uniform_buffer_alignment() * device.uniform_buffer_alignment();
        const auto params = nfsu::gfx::make_uniform_buffer(device, step * 2);
        Block block = {};
        for (int i = 0; i < 2; ++i) {
            float* m = block.clip[i];
            m[0] = m[5] = 0.5f, m[10] = m[15] = 1;
            m[3] = i == 0 ? -0.5f : 0.5f;
            m[7] = i == 0 ? 0.5f : -0.5f;
        }
        params->update(step, &block, sizeof(block));

        canvas.start();
        device.bind_pipeline(pipeline.get());
        device.set_vertex_buffer(0, vb.get(), 0, sizeof(FlatVertex));
        device.set_index_buffer(ib.get());
        device.set_texture(0, white.get(), point());
        device.set_constant_buffer(0, params.get());
        device.bind_uniform_range(0, params.get(), step, sizeof(Block));
        const auto query = device.create_query();
        query->begin();
        device.draw_indexed(PrimitiveTopology::TriangleList, 6, 3, 4, 2, 4);
        query->end();
        check(query->result() == 2 * 32 * 32, "query counts the pixels: " + std::to_string(query->result()));
        const auto p = canvas.pixels();
        check_pixel(p, {0, 0}, at(p, 16, 16), "first instance fills its quarter");
        check((at(p, 16, 16) & 0xffffffu) == 0xff0000u, "colour of the second quad");
        check((at(p, 48, 48) & 0xffffffu) == 0xff0000u, "second instance");
        check(at(p, 48, 16) == kBlack && at(p, 16, 48) == kBlack, "nothing in the other quarters");
    });
}

NFSU_TEST(render_cube_faces) {
    with_device([](Device& device) {
        const CubeTextureDesc desc{16, 1, Format::BGRA8, true};
        const auto cube = device.create_cube_texture(desc);
        const auto depth = make_target_texture(device, Format::Depth24Stencil8, 16);
        for (int face = 0; face < 6; ++face) {
            const auto target = device.create_cube_render_target(cube.get(), CubeFace(face), 0, depth.get());
            device.set_render_target(target.get());
            device.clear(ClearPlanes::ColorDepth, 0xff000000u + uint32_t(face + 1));
            device.set_render_target(nullptr);
        }
        bool all = true;
        for (int face = 0; face < 6; ++face) {
            const TextureData data = cube->lock(CubeFace(face), 0, LockMode::Read);
            all = all && data.bits && *static_cast<const uint32_t*>(data.bits) == 0xff000000u + uint32_t(face + 1);
            cube->unlock(CubeFace(face), 0);
        }
        check(all, "six faces, each with its own picture");
    });
}

// Resources may go while the device or a snapshot still names them.
NFSU_TEST(render_freed_resources) {
    with_device([](Device& device) {
        const Canvas canvas(device);
        const auto white = make_texture(device, 1, {kWhite});
        SpriteRenderer sprite(device, kOpaque, SpriteMode::Modulate);
        const auto draw = [&](Texture* texture, uint32_t color) {
            sprite.draw(texture, point(), {quad({0, 0, 64, 64}, color).data(), 4, PrimitiveTopology::TriangleStrip});
        };
        canvas.start();
        StateSnapshot with_texture, with_buffer, with_target;
        {
            const auto texture = make_texture(device, 1, {kRed});
            draw(texture.get(), kWhite);
            with_texture = device.save_state();
            const auto buffer = nfsu::gfx::make_uniform_buffer(device, 16);
            device.set_constant_buffer(0, buffer.get());
            with_buffer = device.save_state();
            const Canvas other(device);
            other.start();
            with_target = device.save_state();
        }
        check(device.current_target() == device.back_buffer_target(), "a freed target falls back to the back buffer");
        device.restore_state(with_target);
        device.restore_state(with_buffer);
        device.restore_state(with_texture);
        check(device.current_target() == canvas.target.get(), "the living target is back");
        draw(white.get(), kGreen);
        check(at(canvas.pixels(), 5, 5) == kGreen, "drawing goes on");
    });
}

// A new size of the window: Direct3D 9 loses everything it does not keep a copy of, the game must not notice.
NFSU_TEST(render_resize) {
    with_device([](Device& device) {
        const Canvas canvas(device);
        const auto red = make_texture(device, 1, {kRed});
        const auto query = device.create_query();
        SpriteRenderer sprite(device, kOpaque, SpriteMode::Modulate);
        const auto draw = [&] {
            canvas.start();
            query->begin();
            sprite.draw(red.get(), point(), {quad({0, 0, 64, 64}, kWhite).data(), 4, PrimitiveTopology::TriangleStrip});
            query->end();
            check(at(canvas.pixels(), 32, 32) == kRed, "texture in the target");
            check(query->result() == 64 * 64, "query");
        };
        draw();
        device.end_frame(false);
        device.resize(320, 200);
        check(device.width() == 320 && device.height() == 200, "new size");
        std::vector<uint8_t> shot;
        // A dragged or maximized window only resizes: the size the game draws for and the back buffer have to agree.
        for (const auto& [width, height] : {std::pair{640, 480}, std::pair{320, 200}}) {
            device.resize(width, height);
            check(device.begin_frame(kBlue), "frame after a resize");
            device.end_frame(false);
            check(device.width() == width && device.height() == height && device.read_back_buffer(shot) &&
                      shot.size() == size_t(width) * size_t(height) * 4,
                  "size and back buffer follow a resize");
        }
        check(device.set_windowed(300, 180) && device.width() == 300 && device.height() == 180, "window mode");
        check(device.begin_frame(kBlue), "frame after the new size");
        draw();
        device.set_render_target(nullptr);
        check(device.viewport().width == 300 && device.viewport().height == 180, "viewport of the new size");
        check(device.read_back_buffer(shot) && shot.size() == size_t(300) * 180 * 4 && shot[0] == 255 && shot[2] == 0,
              "back buffer of the new size");
    });
}

// Every shader of the game with the bindings the game uses: a mistake in the text or the interface shows here instead
// of at run time.
NFSU_TEST(render_shaders) {
    with_device([](Device& device) {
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
        auto compile = [&](const char* name, const ShaderCode& vs, const ShaderCode& ps,
                           std::initializer_list<AttributeBinding> attrs,
                           std::initializer_list<UniformBlockBinding> blocks,
                           std::initializer_list<SamplerBinding> samplers) {
            try {
                auto program = nfsu::gfx::make_program(device, vs, ps, {attrs, blocks, samplers});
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
        compile("carsmooth", g_carsmooth_vs, g_carsmooth_ps, car_attrs, {{"CarParams", 0}}, {{"s0", 0}, {"s1", 1}});
        compile("glowbright", g_filter_vs, g_glowbright_ps, filter_attrs, {{"FilterParams", 0}},
                {{"s0", 0}, {"s1", 1}, {"s2", 2}, {"s3", 3}});
        compile("glowcompose", g_filter_vs, g_glowcompose_ps, filter_attrs, {{"FilterParams", 0}},
                {{"s0", 0}, {"s1", 1}});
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
    });
}
