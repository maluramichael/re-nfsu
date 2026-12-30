// The enhanced look (docs/enhanced-look.md), against every backend, each in a window that is never shown.
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "backend_device.h"
#include "check.h"
#include "core/background.h"
#include "fx/race_effects.h"
#include "gfx/draw_helpers.h"
#include "gfx/lamp_shadow.h"
#include "gfx/world_shaders.h"
#include "platform/window.h"
#include "render/device.h"
#include "scene/world_effects.h"

using namespace nfsu;
using namespace nfsu::render;
using nfsu::test::check;

namespace {

constexpr int kSize = 64;
constexpr bool kHidden = false;
constexpr uint32_t kBlack = 0xff000000u;

struct WorldVertex {  // solid_stride::kWorld
    float x, y, z;
    uint32_t argb;
    float u, v;
};
static_assert(sizeof(WorldVertex) == 24);

// A wall across the way of the lamps, which look along x.
std::array<WorldVertex, 4> wall(float x, float half_width, float half_height) {
    return {{{x, half_width, half_height, kBlack, 0, 0},
             {x, -half_width, half_height, kBlack, 0, 0},
             {x, half_width, -half_height, kBlack, 0, 0},
             {x, -half_width, -half_height, kBlack, 0, 0}}};
}

std::unique_ptr<Texture> white_texture(Device& device) {
    auto texture = device.create_texture(TextureDesc{1, 1, 1, Format::BGRA8});
    const TextureData data = texture->lock();
    if (data.bits) *static_cast<uint32_t*>(data.bits) = 0xffffffffu;
    texture->unlock();
    return texture;
}

struct Scene {
    explicit Scene(Device& d) : device(d), shaders(&d, headlight_ramp_texels()), white(white_texture(d)) {}

    void draw(WorldShaders::Program program, const std::array<WorldVertex, 4>& strip) {
        shaders.arena_reset();
        const uint32_t params = shaders.arena_add(program, 1, 0, 0);
        shaders.arena_set(program, params, 0, LampShadow::clip(lamp.view_projection));
        if (program == WorldShaders::Headlight)
            shaders.arena_set_lamp(program, params, 0,
                                   headlight_texture_matrix(Mat4::identity(), lamp.view_projection));
        shaders.arena_upload(program);
        device.bind_pipeline(shaders.pipeline(program, sizeof(WorldVertex), {}));
        device.bind_uniform_range(0, shaders.arena_buffer(program), params, shaders.arena_block_size(program));
        const SamplerDesc clamp = gfx::clamp_sampler(Filter::Point);
        device.set_texture(0, white.get(), clamp);
        if (program == WorldShaders::Headlight) {
            device.set_texture(1, white.get(), clamp);
            device.set_texture(2, shaders.headlight_ramp(), clamp);
            device.set_texture(3, shaders.lamp_shadow()->distances(), clamp);
        }
        device.draw_immediate(PrimitiveTopology::TriangleStrip, 4, strip.data(), sizeof(WorldVertex));
    }

    Device& device;
    WorldShaders shaders;
    std::unique_ptr<Texture> white;
    HeadlightProjector lamp = headlight_projector(Mat4::identity());
};

std::vector<uint32_t> read(Texture& texture) {
    std::vector<uint32_t> out;
    const TextureData data = texture.lock(0, LockMode::Read);
    check(data.bits != nullptr, "the picture can be read");
    for (int y = 0; data.bits && y < kSize; ++y) {
        const auto* row = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(data.bits) + y * data.pitch);
        out.insert(out.end(), row, row + kSize);
    }
    texture.unlock();
    return out;
}

// Seen from the lamps: a small wall 10 m away takes the light from the middle of a large one 30 m away.
void headlight_shadow(Device& device) {
    check(device.look() == Look::Enhanced, "the look that was asked for");
    if (!LampShadow::supported(device)) return;
    Scene scene(device);
    const auto color = device.create_texture(target_desc(kSize, kSize, Format::BGRA8));
    const auto depth = device.create_texture(target_desc(kSize, kSize, Format::Depth24Stencil8));
    const auto target = device.create_render_target(color.get(), 0, depth.get());
    const auto picture = [&](bool blocked) {
        scene.shaders.lamp_shadow()->begin(device);
        scene.draw(WorldShaders::LampDepth, wall(30, 90, 60));
        if (blocked) scene.draw(WorldShaders::LampDepth, wall(10, 3, 2));
        device.set_render_target(target.get());
        device.clear(ClearPlanes::All, kBlack);
        scene.draw(WorldShaders::Headlight, wall(30, 90, 60));
        return read(*color);
    };
    const auto red = [](const std::vector<uint32_t>& p, int x, int y) {
        return p.at(size_t(y * kSize + x)) >> 16 & 255;
    };
    const auto open = picture(false), blocked = picture(true);
    check(red(open, 32, 32) == 255 && red(open, 8, 32) == 255, "a wall does not shade itself");
    check(red(blocked, 32, 32) == 0, "no light behind the small wall");
    check(red(blocked, 8, 32) == 255 && red(blocked, 56, 32) == 255 && red(blocked, 32, 6) == 255, "light beside it");
}

}  // namespace

NFSU_TEST(render_headlight_shadow) {
    set_background_mode();
    for (const Backend backend : built_backends()) {
        const Window window("nfsu enhanced look", 256, 256, kHidden);
        DeviceDesc desc{window.handle(), window.width(), window.height(), backend};
        desc.look = Look::Enhanced;
        const std::unique_ptr<Device> device = test::backend_device(desc);
        check(device->begin_frame(kBlack), "frame starts");
        headlight_shadow(*device);
        device->end_frame(false);
        gfx::notify_device_destroyed(device.get());
    }
}

NFSU_TEST(render_enhanced_look_keeps_post_without_blur) {
    set_background_mode();
    for (const Backend backend : built_backends()) {
        const Window window("nfsu enhanced post", 256, 256, kHidden);
        for (const Look look : {Look::Original, Look::Enhanced}) {
            DeviceDesc desc{window.handle(), window.width(), window.height(), backend};
            desc.look = look;
            const std::unique_ptr<Device> device = test::backend_device(desc);
            check(device->begin_frame(kBlack), "frame starts");
            fx::EffectsOptions options;
            options.motion_blur = false;
            options.light_streaks = false;
            options.particles = false;
            options.flares = false;
            fx::RaceEffects effects(device.get(), "", options);
            const bool target = effects.begin_scene(kBlack, {0, 0, 64, 64});
            check(target == (look == Look::Enhanced),
                  std::string("enhanced look keeps the post target without motion blur: ") + render::look_name(look));
            if (target) effects.end_scene();
            device->end_frame(false);
            gfx::notify_device_destroyed(device.get());
        }
    }
}
