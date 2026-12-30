// What the mouse does to the car in the menus (scene/fe_free_look.h) and what it does not: docs/frontend/mouse.md.
#include <cmath>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/background.h"
#include "core/file.h"
#include "frontend/feng_package.h"
#include "frontend/menu_mouse.h"
#include "platform/window.h"
#include "scene/fe_free_look.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

bool close(float a, float b) {
    return std::fabs(a - b) < 0.01f;
}

// A view of a part as the garage has them.
FeCameraParams wheel_view() {
    FeCameraParams p = FeCameraParams::orbit();
    p.yaw = 160;
    p.elevation = 91;
    p.distance = 3.6f;
    p.fov = 40;
    p.offset = {0, 0.25f, 0};
    p.target = {1.1f, 0.6f, 0.4f};
    return p;
}

}  // namespace

NFSU_TEST(menu_mouse_turns_the_car) {
    set_background_mode();
    constexpr bool kShow = false;
    Window w("nfsu test drag", 1280, 960, kShow);
    const ScreenRect screen{0, 0, 1280, 960};
    w.inject_mouse(100, 100);
    w.inject_mouse(300, 140);
    check(menu_pointer(w.take_mouse(), screen).drag_x == 0, "a movement without the button is no drag");
    w.inject_drag(80, 40);
    w.inject_drag(40, 0);
    const MenuPointer drag = menu_pointer(w.take_mouse(), screen);
    check(close(drag.drag_x, 60) && close(drag.drag_y, 20), "the ways of one frame add up, in points of the menu");
    check(menu_pointer(w.take_mouse(), screen).drag_x == 0, "and count once");

    const FeCameraParams start = FeCameraParams::orbit();
    const FeCameraParams turned = fe_camera_turned(start, drag.drag_x, drag.drag_y);
    check(close(turned.yaw, start.yaw + 30) && close(turned.elevation, start.elevation + 10), "half a degree a point");
    check(close(fe_camera_turned(start, -400, 0).yaw, start.yaw - 200 + 360), "the yaw stays within a full turn");
    check(fe_camera_turned(start, 0, 900).elevation == 140 && fe_camera_turned(start, 0, -900).elevation == 85,
          "the elevation ends at 85 and 140 degrees");
    check(fe_camera_settled(turned, 0.1f) == turned, "the car stays as it was turned");
}

NFSU_TEST(menu_mouse_wheel_leaves_the_part) {
    set_background_mode();
    constexpr bool kShow = false;
    Window w("nfsu test wheel", 640, 480, kShow);
    w.inject_wheel();
    const ScreenRect screen{0, 0, 640, 480};
    check(menu_pointer(w.take_mouse(), screen).wheel, "the wheel arrives, wherever the pointer is");
    check(!menu_pointer(w.take_mouse(), screen).wheel, "and counts once");

    const FeCameraParams part = wheel_view();
    FeCameraParams camera = part;
    for (int i = 0; i < 30; ++i) camera = fe_camera_settled(camera, 1 / 60.0f);
    check(camera.distance > part.distance && camera.distance < 6, "after half a second on the way");
    for (int i = 0; i < 60; ++i) camera = fe_camera_settled(camera, 1 / 60.0f);
    FeCameraParams standard = FeCameraParams::orbit();
    standard.yaw = part.yaw;
    standard.elevation = part.elevation;
    check(camera == standard, "then the standard view from the same side");
    check(fe_camera_settled(standard, 1 / 60.0f) == standard, "in the standard view the wheel changes nothing");
}

// 0x41e670 shows PCHELP_<label> for a text object with flag 0x10. No package has one, so no help text ever appears.
NFSU_TEST_DATA(menu_mouse_no_help_texts) {
    constexpr uint32_t kHelpFlag = 0x10;
    int texts = 0, with_help = 0;
    for (const char* file : {"FrontEnd/FrontB.lzc", "Global/GLOBALB.BUN", "Global/InGameB.lzc"}) {
        for (const FengPackage& p : load_feng_packages(ChunkFile::load(path_join(game_dir, file)))) {
            for (const FengObject& o : p.objects) {
                if (o.type != ObjectType::String) continue;
                ++texts;
                if (o.flags & kHelpFlag) ++with_help;
            }
        }
    }
    check(texts > 2000, "the texts of all menus: " + std::to_string(texts));
    check(with_help == 0, "texts with a help text: " + std::to_string(with_help));
}
