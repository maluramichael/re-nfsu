// The puddle at the foot of the slope on track 1005 (RDD_VIADUCTWATER): a mirror with a hard edge that is black where
// only the sky would show, as in recordings of the original (docs/module-world_render.md, "The puddle on track 1005").
// NFSU_SHOT_DIR=<folder> saves the picture as road_puddle.bmp.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "check.h"
#include "core/background.h"
#include "core/file.h"
#include "gfx/device.h"
#include "gfx/texture_cache.h"
#include "platform/window.h"
#include "scene/camera_view.h"
#include "scene/city.h"
#include "scene/free_camera.h"
#include "scene/world_effects.h"
#include "scene/world_view.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr int kWidth = 640, kHeight = 480;

struct Area {
    int left, top, right, bottom;
};
struct Mean {
    float red = 0, green = 0, blue = 0;
    float brightest() const { return std::max({red, green, blue}); }
};

// Parts of the puddle on the screen.
constexpr Area kBridge = {225, 238, 285, 265}, kSky = {235, 284, 355, 296}, kKerb = {440, 266, 462, 284};

Mean mean_of(const std::vector<uint8_t>& bgra, const Area& area) {
    Mean sum;
    for (int y = area.top; y < area.bottom; ++y)
        for (int x = area.left; x < area.right; ++x) {
            const uint8_t* pixel = &bgra[size_t(y * kWidth + x) * 4];
            sum.blue += pixel[0], sum.green += pixel[1], sum.red += pixel[2];
        }
    const float count = float((area.right - area.left) * (area.bottom - area.top));
    return {sum.red / count, sum.green / count, sum.blue / count};
}

size_t different_pixels(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    if (a.size() != b.size()) return std::max(a.size(), b.size()) / 4;
    size_t count = 0;
    for (size_t i = 0; i < a.size(); i += 4) count += !std::equal(&a[i], &a[i] + 4, &b[i]);
    return count;
}

// Looks down the slope from about where the chase camera is.
CityView view_down_the_slope(int width, int height) {
    constexpr float kDegree = 3.14159265f / 180.0f;
    FreeCamera camera;
    camera.position = {-17.0f, 82.0f, 32.8f};
    camera.yaw = -113.0f * kDegree;
    camera.pitch = -10.0f * kDegree;
    CityView view;
    view.eye = camera.position;
    view.forward = camera.forward();
    view.view = camera.view();
    view.projection = game_projection(CameraView{}.fov, float(width), float(height), 0.5f, 3000.0f);
    view.viewport_width = float(width);
    view.flags = player_view_flags(false);
    return view;
}

// The city on a device of its own, drawn at the size the device has.
struct Slope {
    Window window;
    Device device;
    TextureCache textures{device.get()};
    City city;

    Slope(const std::string& game, int width, int height, const DeviceOptions& options = {})
        : window("nfsu road_puddle", width, height),
          device(window.handle(), window.width(), window.height(), options),
          city(device.get(), textures, game, 1005) {}

    std::vector<uint8_t> picture(int road_reflection) {
        CityView view = view_down_the_slope(device.width(), device.height());
        view.options.road_reflection = road_reflection;
        std::vector<uint8_t> bgra;
        window.pump_messages();
        if (!device.begin_frame(City::clear_color())) return bgra;
        city.draw(device.get(), textures, view);
        device.end_frame();
        if (!device.read_back_buffer(bgra) || bgra.size() != size_t(device.width()) * size_t(device.height()) * 4)
            bgra.clear();
        return bgra;
    }
};

}  // namespace

NFSU_TEST_DATA(road_puddle_1005) {
    set_background_mode();
    Slope slope(game_dir, kWidth, kHeight);
    const std::vector<uint8_t> dry = slope.picture(0), wet = slope.picture(2);
    const char* dir = std::getenv("NFSU_SHOT_DIR");
    if (dir && *dir) slope.device.save_screenshot(path_join(dir, "road_puddle.bmp"));
    check(!dry.empty() && !wet.empty(), "picture read back");
    if (dry.empty() || wet.empty()) return;

    const auto text = [](float value) { return std::to_string(value); };
    const Mean bridge = mean_of(wet, kBridge), kerb = mean_of(wet, kKerb);
    const float bridge_dry = mean_of(dry, kBridge).brightest(), sky = mean_of(wet, kSky).brightest();
    check(bridge_dry < 12, "without the reflection the water is almost black: " + text(bridge_dry));
    check(bridge.brightest() > bridge_dry + 20, "the bridge shows in it: " + text(bridge.brightest()));
    check(sky < 12, "the sky is not mirrored, that part stays black: " + text(sky));
    check(kerb.red > 1.5f * kerb.green && kerb.red > 40,
          "the red kerb shows in it: " + text(kerb.red) + " red, " + text(kerb.green) + " green");
}

// A new size of the window makes the picture of the reflection again: afterwards everything looks as if the window had
// always been that large.
NFSU_TEST_DATA(road_reflection_after_a_new_size) {
    set_background_mode();
    constexpr int kLargeWidth = 2 * kWidth, kLargeHeight = 2 * kHeight;
#ifdef _WIN32
    const std::vector<render::Backend> backends = {render::Backend::Direct3D9, render::Backend::OpenGl};
#else
    const std::vector<render::Backend> backends = {render::Backend::OpenGl};
#endif
    for (const render::Backend backend : backends) {
        DeviceOptions options;
        options.backend = backend;
        Slope resized(game_dir, kWidth, kHeight, options);
        const std::vector<uint8_t> small = resized.picture(2);
        resized.device.resize(kLargeWidth, kLargeHeight);
        const std::vector<uint8_t> grown = resized.picture(2);
        resized.device.resize(kWidth, kHeight);
        check(!small.empty() && resized.picture(2) == small, "back at the old size: the same picture");

        resized.device.resize(kLargeWidth, kLargeHeight);
        check(!grown.empty() && resized.picture(2) == grown, "large again: the same picture");
        // City::sort_opaque goes by the addresses of the models, so a pixel or two between surfaces at the same depth
        // differ from one loaded city to the next.
        constexpr size_t kFromDrawOrder = 16;
        const size_t fresh = different_pixels(Slope(game_dir, kLargeWidth, kLargeHeight, options).picture(2), grown);
        check(fresh <= kFromDrawOrder,
              "a window that was large from the start shows the same: " + std::to_string(fresh) + " pixels differ");
        options.reflections = render::Reflections::Original;
        const size_t coarse = different_pixels(Slope(game_dir, kLargeWidth, kLargeHeight, options).picture(2), grown);
        check(coarse > 100 * kFromDrawOrder,
              "the original size of the reflection looks different: " + std::to_string(coarse) + " pixels differ");
    }
}
