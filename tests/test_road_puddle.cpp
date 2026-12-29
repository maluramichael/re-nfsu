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

// Looks down the slope from about where the chase camera is.
CityView view_down_the_slope() {
    constexpr float kDegree = 3.14159265f / 180.0f;
    FreeCamera camera;
    camera.position = {-17.0f, 82.0f, 32.8f};
    camera.yaw = -113.0f * kDegree;
    camera.pitch = -10.0f * kDegree;
    CityView view;
    view.eye = camera.position;
    view.forward = camera.forward();
    view.view = camera.view();
    view.projection = game_projection(CameraView{}.fov, float(kWidth), float(kHeight), 0.5f, 3000.0f);
    view.viewport_width = float(kWidth);
    view.flags = player_view_flags(false);
    return view;
}

}  // namespace

NFSU_TEST_DATA(road_puddle_1005) {
    set_background_mode();
    Window window("nfsu road_puddle", kWidth, kHeight);
    Device device(window.handle(), window.width(), window.height());
    TextureCache textures(device.get());
    City city(device.get(), textures, game_dir, 1005);

    const auto picture = [&](int road_reflection) {
        CityView view = view_down_the_slope();
        view.options.road_reflection = road_reflection;
        std::vector<uint8_t> bgra;
        window.pump_messages();
        if (!device.begin_frame(City::clear_color())) return bgra;
        city.draw(device.get(), textures, view);
        device.end_frame();
        if (!device.get()->read_back_buffer(bgra) || bgra.size() != size_t(kWidth) * kHeight * 4) bgra.clear();
        return bgra;
    };
    const std::vector<uint8_t> dry = picture(0), wet = picture(2);
    const char* dir = std::getenv("NFSU_SHOT_DIR");
    if (dir && *dir) device.save_screenshot(path_join(dir, "road_puddle.bmp"));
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
