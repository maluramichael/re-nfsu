// The state of the mouse for the menus, the same on every platform. window_win32.cpp and window_sdl.cpp feed it.
#include "core/background.h"
#include "platform/window.h"

namespace nfsu {

bool Window::real_mouse_counts() const {
    return !background_mode() && !spectator_ && !ignore_mouse_;
}

void Window::mouse_at(int x, int y) {
    // Windows reports a move also when something else changed under a resting pointer.
    if (!mouse_.inside || x != mouse_.x || y != mouse_.y) mouse_.moved = true;
    if (mouse_.held) inject_drag(x - mouse_.x, y - mouse_.y);
    mouse_.x = x;
    mouse_.y = y;
    mouse_.inside = x >= 0 && y >= 0 && x < width_ && y < height_;
}

void Window::mouse_gone() {
    mouse_.inside = mouse_.moved = mouse_.clicked = mouse_.held = false;
}

void Window::inject_click(int x, int y) {
    mouse_at(x, y);
    mouse_.clicked = true;
}

void Window::inject_drag(int dx, int dy) {
    mouse_.drag_x += dx;
    mouse_.drag_y += dy;
}

}  // namespace nfsu
