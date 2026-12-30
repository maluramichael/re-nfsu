#pragma once
// Mouse in -keys: "mouse:X:Y" moves the pointer, "click:X:Y" also presses. X and Y count on the menu screen, 640 x 480
// with the origin in the middle, as in the FEng packages. "drag:X:Y" is a way of X, Y points with the button held,
// "wheel" turns the wheel.
#include <cmath>
#include <cstdio>
#include <string>

#include "core/log.h"
#include "gfx/viewport.h"
#include "platform/window.h"

namespace nfsu::app {

inline bool press_scripted_mouse(Window& window, const std::string& key, const ScreenRect& screen) {
    if (key == "wheel") {
        log_line("-keys: wheel");
        window.inject_wheel();
        return true;
    }
    if (float dx = 0, dy = 0; std::sscanf(key.c_str(), "drag:%f:%f", &dx, &dy) == 2) {
        log_line("-keys: %s", key.c_str());
        window.inject_drag(int(std::lround(dx * screen.w / float(kVirtualWidth))),
                           int(std::lround(dy * screen.h / float(kVirtualHeight))));
        return true;
    }
    const bool click = key.compare(0, 6, "click:") == 0;
    if (!click && key.compare(0, 6, "mouse:") != 0) return false;
    float x = 0, y = 0;
    if (std::sscanf(key.c_str() + 6, "%f:%f", &x, &y) != 2) {
        log_line("-keys: '%s' is not %.5s:X:Y", key.c_str(), key.c_str());
        return true;
    }
    log_line("-keys: %s", key.c_str());
    const int px = int(std::floor(screen.x + (x + 320.0f) * screen.w / float(kVirtualWidth)));
    const int py = int(std::floor(screen.y + (y + 240.0f) * screen.h / float(kVirtualHeight)));
    if (click)
        window.inject_click(px, py);
    else
        window.inject_mouse(px, py);
    return true;
}

}  // namespace nfsu::app
