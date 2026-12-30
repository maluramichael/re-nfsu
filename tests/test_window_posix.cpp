// The SDL window (engine/platform/window_sdl.cpp) hidden and without focus: sizes are real pixels also on a Retina
// display, changes of size arrive, the loss of focus lets go of the keys. Events come from SDL_PushEvent. The visible
// part (borderless in its own Space, a real drag at the frame) needs a person.
#include <SDL.h>

#include <cstdlib>
#include <string>

#include "check.h"
#include "core/background.h"
#include "platform/os.h"
#include "platform/window.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

SDL_Window* sdl_of(const Window& w) {
    return static_cast<SDL_Window*>(w.handle());
}

constexpr bool kVisible = false;

void push_key(const Window& w, SDL_EventType type, SDL_Keycode key, Uint16 mod) {
    SDL_Event e = {};
    e.type = type;
    e.key.windowID = SDL_GetWindowID(sdl_of(w));
    e.key.keysym.sym = key;
    e.key.keysym.mod = mod;
    SDL_PushEvent(&e);
}

void press_key(const Window& w, SDL_Keycode key, Uint16 mod) {
    push_key(w, SDL_KEYDOWN, key, mod);
}

void push_window_event(const Window& w, SDL_WindowEventID id) {
    SDL_Event e = {};
    e.type = SDL_WINDOWEVENT;
    e.window.windowID = SDL_GetWindowID(sdl_of(w));
    e.window.event = Uint8(id);
    SDL_PushEvent(&e);
}

std::string size_text(int w, int h) {
    return std::to_string(w) + "x" + std::to_string(h);
}

}  // namespace

NFSU_TEST(window_sizes_are_real_pixels) {
    set_background_mode();
    const Window w("nfsu test sizes", 1280, 960, kVisible);
    int pw = 0, ph = 0, lw = 0, lh = 0;
    SDL_GL_GetDrawableSize(sdl_of(w), &pw, &ph);
    SDL_GetWindowSize(sdl_of(w), &lw, &lh);
    check(w.width() == 1280 && w.height() == 960 && pw == 1280 && ph == 960,
          "asked for 1280x960, drawable " + size_text(pw, ph) + ", " + size_text(lw, lh) + " points");

    SDL_Rect bounds = {};
    SDL_GetDisplayBounds(0, &bounds);
#ifdef __APPLE__
    check((SDL_GetWindowFlags(sdl_of(w)) & SDL_WINDOW_ALLOW_HIGHDPI) != 0, "the window takes the full Retina size");
#endif

    int mw = 0, mh = 0;
    w.monitor_size(mw, mh);
    check(mw == int(bounds.w * (double(pw) / lw)) && mh == int(bounds.h * (double(ph) / lh)),
          "monitor in pixels: " + size_text(mw, mh));
    int ww = 0, wh = 0, aw = 0, ah = 0;
    w.work_area(ww, wh);
    Window::primary_work_area(aw, ah);
    check(aw == ww && ah == wh, "work area before and with a window: " + size_text(aw, ah));
}

NFSU_TEST(window_size_changes_arrive) {
    set_background_mode();
    Window w("nfsu test resize", 1280, 960, kVisible);
    w.pump_messages();
    w.take_resized();
    w.set_windowed(1024, 768);
    check(w.width() == 1024 && w.height() == 768 && w.take_resized(),
          "set_windowed: " + size_text(w.width(), w.height()));
    int lw = 0, lh = 0;
    SDL_GetWindowSize(sdl_of(w), &lw, &lh);
    SDL_SetWindowSize(sdl_of(w), lw * 3 / 4, lh / 2);  // as if dragged at the frame
    w.pump_messages();
    check(w.width() == 768 && w.height() == 384 && w.take_resized(),
          "the drawing area follows the window: " + size_text(w.width(), w.height()));
    check(!w.take_resized(), "told once");
}

NFSU_TEST(window_focus_loss_lets_go_of_the_keys) {
    set_background_mode();
    Window w("nfsu test focus", 640, 480, kVisible);
    w.pump_messages();
    press_key(w, SDLK_UP, KMOD_NONE);
    w.pump_messages();
    check(w.key_down(VK_UP), "the throttle key is down");
    push_window_event(w, SDL_WINDOWEVENT_FOCUS_LOST);
    w.pump_messages();
    check(!w.key_down(VK_UP), "without focus it is up, its release goes to another window");
    w.set_mouse_capture(true);
    check(!w.mouse_captured(), "a window in the background never takes the mouse");

    press_key(w, SDLK_RETURN, KMOD_LGUI);
    w.pump_messages();
    check(w.take_fullscreen_toggle() && !w.key_down(VK_RETURN), "Cmd+Enter switches the mode and is no Enter");
    check(!w.take_fullscreen_toggle(), "once");
}

// A slow frame finds several presses waiting. Each has to be seen down and up by whoever looks once per frame.
NFSU_TEST(window_short_presses_are_not_lost) {
    set_background_mode();
    Window w("nfsu test presses", 640, 480, kVisible);
    w.pump_messages();
    constexpr int kPresses = 3;
    for (int i = 0; i < kPresses; ++i) {
        press_key(w, SDLK_DOWN, KMOD_NONE);
        push_key(w, SDL_KEYUP, SDLK_DOWN, KMOD_NONE);
    }
    for (int i = 0; i < kPresses; ++i) {
        w.pump_messages();
        check(w.key_down(VK_DOWN), "press " + std::to_string(i + 1) + " is seen down");
        w.pump_messages();
        check(!w.key_down(VK_DOWN), "press " + std::to_string(i + 1) + " is seen up");
    }
    w.pump_messages();
    check(!w.key_down(VK_DOWN), "no further press");
}

NFSU_TEST(window_hidden_runs_ignore_the_mouse) {
    set_background_mode();
    Window w("nfsu test mouse", 640, 480, kVisible);
    SDL_Event e = {};
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.windowID = SDL_GetWindowID(sdl_of(w));
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = 20;
    e.button.y = 30;
    SDL_PushEvent(&e);
    e = {};
    e.type = SDL_MOUSEMOTION;
    e.motion.windowID = SDL_GetWindowID(sdl_of(w));
    e.motion.x = 50;
    e.motion.y = 60;
    SDL_PushEvent(&e);
    w.pump_messages();
    const MouseState m = w.take_mouse();
    check(!m.inside && !m.moved && !m.clicked, "movement and click of the real mouse do not reach a hidden run");
}

// The only case with the real path of the mouse: the window stays hidden, the events are our own.
NFSU_TEST(window_drags_while_the_button_is_down) {
    unsetenv("NFSU_BACKGROUND");
    Window w("nfsu test mouse", 640, 480, kVisible);
    int points = 0, unused = 0;
    SDL_GetWindowSize(sdl_of(w), &points, &unused);
    const float pixels = float(w.width()) / float(points);  // 2 on a Retina display
    const auto push = [&](SDL_EventType type, int x, int y) {
        SDL_Event e = {};
        e.type = type;
        if (type == SDL_MOUSEMOTION) {
            e.motion.windowID = SDL_GetWindowID(sdl_of(w));
            e.motion.x = x;
            e.motion.y = y;
        } else {
            e.button.windowID = SDL_GetWindowID(sdl_of(w));
            e.button.button = SDL_BUTTON_LEFT;
            e.button.x = x;
            e.button.y = y;
        }
        SDL_PushEvent(&e);
    };
    push(SDL_MOUSEMOTION, 20, 30);
    push(SDL_MOUSEBUTTONDOWN, 40, 30);
    w.pump_messages();
    MouseState m = w.take_mouse();
    check(m.held && m.clicked && m.drag_x == 0, "the button goes down");
    push(SDL_MOUSEMOTION, 60, 25);
    push(SDL_MOUSEMOTION, 90, 20);
    w.pump_messages();
    m = w.take_mouse();
    check(m.held && float(m.drag_x) == 50 * pixels && float(m.drag_y) == -10 * pixels,
          "the way while it is down: " + size_text(m.drag_x, m.drag_y) + (m.held ? ", held" : ", let go"));
    push(SDL_MOUSEBUTTONUP, 90, 20);
    push(SDL_MOUSEMOTION, 10, 10);
    SDL_Event wheel = {};
    wheel.type = SDL_MOUSEWHEEL;
    wheel.wheel.windowID = SDL_GetWindowID(sdl_of(w));
    wheel.wheel.y = 1;
    SDL_PushEvent(&wheel);
    w.pump_messages();
    m = w.take_mouse();
    check(!m.held && m.moved && m.drag_x == 0, "no drag after it");
    check(m.wheel, "the wheel arrives");
    set_background_mode();
}
