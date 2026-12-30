// How large the pictures of the wet road and of the rear view mirror are (render/look.h), and that they follow a new
// size of the window on every backend, each in a window that is never shown.
#include <array>
#include <memory>
#include <string>

#include "backend_device.h"
#include "check.h"
#include "core/background.h"
#include "gfx/draw_helpers.h"
#include "gfx/offscreen_picture.h"
#include "gfx/sprite.h"
#include "gfx/texture_cache.h"
#include "gfx/world_shaders.h"
#include "platform/window.h"
#include "render/device.h"
#include "scene/rear_view.h"
#include "scene/world_effects.h"

using namespace nfsu;
using namespace nfsu::render;
using nfsu::test::check;

namespace {

constexpr bool kHidden = false, kOpaque = false;
constexpr uint32_t kBlack = 0xff000000u;

std::string text(PictureSize size) {
    return std::to_string(size.width) + " x " + std::to_string(size.height);
}

void check_size(PictureSize is, PictureSize wanted, const std::string& what) {
    check(is == wanted, what + ": " + text(is) + ", wanted " + text(wanted));
}

PictureSize size_of(const RenderTarget* target) {
    return target ? PictureSize{target->width(), target->height()} : PictureSize{};
}

// Leaves the texture bound, as the wet road does at the end of a frame.
void show(Device& device, gfx::SpriteRenderer& sprite, Texture* texture) {
    const std::array<gfx::SpriteVertex, 4> quad = {{{0, 0, 0, 1, 0xffffffffu, 0, 0},
                                                    {8, 0, 0, 1, 0xffffffffu, 1, 0},
                                                    {8, 8, 0, 1, 0xffffffffu, 1, 1},
                                                    {0, 8, 0, 1, 0xffffffffu, 0, 1}}};
    device.set_render_target(device.back_buffer_target());
    sprite.draw(texture, gfx::clamp_sampler(Filter::Linear), {quad.data(), 4, PrimitiveTopology::TriangleFan});
}

void follow_the_screen(Device& device) {
    WorldShaders shaders(&device, headlight_ramp_texels());
    const TextureCache textures(&device);
    RearViewMirror mirror;
    gfx::SpriteRenderer sprite(device, kOpaque, gfx::SpriteMode::Modulate);
    for (const PictureSize screen : {PictureSize{640, 480}, PictureSize{1280, 960}, PictureSize{320, 240}}) {
        const std::string at = "at " + text(screen);
        device.resize(screen.width, screen.height);
        check(device.begin_frame(kBlack), "frame starts " + at);
        check(shaders.ensure_reflection_target(&device), "road picture " + at);
        const StateSnapshot saved = device.save_state();
        check_size(size_of(shaders.reflection_target()),
                   road_reflection_size(device.look(), device.reflections(), screen), "road " + at);
        device.set_render_target(shaders.reflection_target());
        device.clear(ClearPlanes::All, kBlack);
        device.restore_state(saved);
        check(device.current_target() == device.back_buffer_target(), "the back buffer is the target again " + at);
        // Named: AddressSanitizer of MSVC v143 reports a loop over the array of a temporary.
        const StateSnapshot restored = device.save_state();
        for (const Texture* bound : restored.textures)
            check(!bound || bound == shaders.reflection_texture(), "no freed texture is bound " + at);

        check(mirror.begin(&device), "mirror " + at);
        check(mirror.width() == rear_view_size(device.look(), device.reflections(), screen).width, "mirror size " + at);
        mirror.finish(&device, textures);
        mirror.composite(&device, full_screen(screen.width, screen.height));
        show(device, sprite, shaders.reflection_texture());
        device.end_frame(false);
    }
}

void refused_size(Device& device) {
    constexpr PictureSize kTooLarge = {100000, 100000}, kSmall = {320, 240};
    check(device.begin_frame(kBlack), "frame starts");
    gfx::OffscreenPicture picture;
    check(picture.ensure(device, kTooLarge, kSmall, "Test"), "a refused size gets the fallback");
    check_size(size_of(picture.target()), kSmall, "fallback");
    const RenderTarget* kept = picture.target();
    check(picture.ensure(device, kTooLarge, kSmall, "Test") && picture.target() == kept, "not tried in every frame");
    check(!picture.ensure(device, {90000, 90000}, kTooLarge, "Test") && !picture.texture(), "both refused: no picture");
    check(picture.ensure(device, {640, 480}, kSmall, "Test"), "another size is tried again");
    check_size(size_of(picture.target()), {640, 480}, "after a refusal");
    device.end_frame(false);
}

}  // namespace

NFSU_TEST(reflection_sizes) {
    constexpr PictureSize kVga = {640, 480}, kSmaller = {400, 300}, kFullHd = {1920, 1080}, k4k = {3840, 2160};
    struct Case {
        Look look = Look::Original;
        Reflections reflections = Reflections::Screen;
        PictureSize screen, road, mirror;
    };
    constexpr Look kOriginal = Look::Original, kEnhanced = Look::Enhanced;
    constexpr Reflections kScreen = Reflections::Screen, kFixed = Reflections::Original;
    const Case cases[] = {
        {kOriginal, kScreen, kVga, {320, 240}, {256, 64}},
        {kOriginal, kScreen, kSmaller, {320, 240}, {256, 64}},
        {kOriginal, kScreen, kFullHd, {960, 540}, {576, 144}},
        {kOriginal, kScreen, k4k, {1920, 1080}, {1152, 288}},
        {kOriginal, kFixed, kVga, {320, 240}, {256, 64}},
        {kOriginal, kFixed, kSmaller, {320, 240}, {256, 64}},
        {kOriginal, kFixed, kFullHd, {320, 240}, {256, 64}},
        {kOriginal, kFixed, k4k, {320, 240}, {256, 64}},
        {kEnhanced, kScreen, kVga, {1280, 960}, {1024, 256}},
        {kEnhanced, kScreen, kSmaller, {1280, 960}, {1024, 256}},
        {kEnhanced, kScreen, kFullHd, {1280, 960}, {1024, 256}},
        {kEnhanced, kScreen, k4k, {1920, 1080}, {1152, 288}},
        {kEnhanced, kFixed, kVga, {1280, 960}, {1024, 256}},
        {kEnhanced, kFixed, kSmaller, {1280, 960}, {1024, 256}},
        {kEnhanced, kFixed, kFullHd, {1280, 960}, {1024, 256}},
        {kEnhanced, kFixed, k4k, {1280, 960}, {1024, 256}},
    };
    for (const Case& c : cases) {
        const std::string name =
            std::string(look_name(c.look)) + ", " + reflections_name(c.reflections) + ", " + text(c.screen);
        check_size(road_reflection_size(c.look, c.reflections, c.screen), c.road, "road, " + name);
        check_size(rear_view_size(c.look, c.reflections, c.screen), c.mirror, "mirror, " + name);
    }
}

NFSU_TEST(render_reflections_follow_the_screen) {
#ifdef _WIN32
    constexpr std::array kBackends = {Backend::Direct3D9, Backend::OpenGl};
#else
    constexpr std::array kBackends = {Backend::OpenGl};
#endif
    set_background_mode();
    for (const Backend backend : kBackends)
        for (const Reflections reflections : {Reflections::Screen, Reflections::Original}) {
            const Window window("nfsu reflection size", 640, 480, kHidden);
            DeviceDesc desc{window.handle(), window.width(), window.height(), backend};
            desc.reflections = reflections;
            const std::unique_ptr<Device> device = test::backend_device(desc);
            check(device->reflections() == reflections, "the setting that was asked for");
            follow_the_screen(*device);
            refused_size(*device);
            gfx::notify_device_destroyed(device.get());
        }
}
