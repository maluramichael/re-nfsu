// SDL2-Gegenstück zu window_win32.cpp (macOS, Linux): dieselbe Schnittstelle (platform/window.h), Fenster mit
// OpenGL-Kontext-Wunsch für die Grafik (gfx/device). Tasten kommen als Virtual-Key (anvil re::sdl::vk_from_key),
// damit Tastenzustand, Belegung und Menü unter Windows und hier dieselben sind. All sizes are real pixels, as on
// Windows; SDL counts in points, on a Retina display a point has two pixels per axis (PixelScale).
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/background.h"
#include "platform/window.h"
#include "re/sdl/keymap.h"

namespace nfsu {
namespace {

SDL_Window* sdl_window(HWND h) {
    return static_cast<SDL_Window*>(h);
}

void init_video_once() {
    // Hintergrundmodus: kein Dock-Eintrag, kein Vordergrund (SDL_MAC_BACKGROUND_APP vor dem ersten SDL_Init).
    if (background_mode()) SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0)
        throw std::runtime_error(std::string("SDL video: ") + SDL_GetError());
}

void set_gl_attributes() {
    // OpenGL 4.1 Core: die höchste Fassung, die macOS (auch auf Apple Silicon) anbietet.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
}

// Pixels per point of the display a window is on.
struct PixelScale {
    double x = 1, y = 1;

    explicit PixelScale(SDL_Window* win) {
        int pw = 0, ph = 0, lw = 0, lh = 0;
        SDL_GL_GetDrawableSize(win, &pw, &ph);
        SDL_GetWindowSize(win, &lw, &lh);
        if (pw > 0 && lw > 0) x = double(pw) / lw;
        if (ph > 0 && lh > 0) y = double(ph) / lh;
    }
    int points_x(int pixels) const { return int(std::lround(pixels / x)); }
    int points_y(int pixels) const { return int(std::lround(pixels / y)); }
};

// The same for the main display before there is a window: SDL2 tells it only through one, so a hidden one asks.
PixelScale main_display_scale() {
    set_gl_attributes();
    SDL_Window* probe = SDL_CreateWindow("", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 64, 64,
                                         SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN | SDL_WINDOW_ALLOW_HIGHDPI);
    const PixelScale scale(probe);
    if (probe) SDL_DestroyWindow(probe);
    return scale;
}

}  // namespace

Window::Window(const std::string& title, int width, int height, bool visible) {
    init_video_once();
    const PixelScale scale = main_display_scale();
    set_gl_attributes();
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    // Hintergrundmodus und unsichtbare Fenster der Tests: nie gezeigt, gezeichnet wird in einen eigenen Puffer.
    if (!visible || background_mode()) flags |= SDL_WINDOW_HIDDEN;
    SDL_Window* win = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       scale.points_x(width), scale.points_y(height), flags);
    if (!win) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
        throw std::runtime_error(std::string("SDL_CreateWindow fehlgeschlagen: ") + SDL_GetError());
    }
    hwnd_ = win;
    id_ = SDL_GetWindowID(win);
    visible_ = (flags & SDL_WINDOW_HIDDEN) == 0;
    width_ = width;
    height_ = height;
    refresh_size();
    resized_ = false;
}

Window::~Window() {
    if (captured_) SDL_SetWindowGrab(sdl_window(hwnd_), SDL_FALSE);
    if (hwnd_) SDL_DestroyWindow(sdl_window(hwnd_));
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
}

void Window::refresh_size() {
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(sdl_window(hwnd_), &w, &h);
    if (w <= 0 || h <= 0) SDL_GetWindowSize(sdl_window(hwnd_), &w, &h);
    if (w > 0 && h > 0 && (w != width_ || h != height_)) {
        width_ = w;
        height_ = h;
        resized_ = true;
    }
}

void Window::set_title(const std::string& title) {
    SDL_SetWindowTitle(sdl_window(hwnd_), title.c_str());
}

bool Window::pump_messages() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) handle_event(&e);
    update_capture();
    return !closed_;
}

bool Window::take_resized() {
    const bool r = resized_;
    resized_ = false;
    return r;
}

bool Window::take_fullscreen_toggle() {
    const bool r = toggle_requested_;
    toggle_requested_ = false;
    return r;
}

void Window::release_key(int vk) {
    // Nur was dieses Fenster auch als gedrückt gesehen hat (nicht die Eingabetaste von Alt+Enter).
    if (keys_[vk] && !stale_[vk]) released_[vk] = true;
    keys_[vk] = stale_[vk] = false;
}

bool Window::take_release(int virtual_key) {
    const bool r = released_[virtual_key & 0xff];
    released_[virtual_key & 0xff] = false;
    return r;
}

void Window::forget_releases() {
    for (int i = 0; i < 256; ++i) {
        released_[i] = false;
        stale_[i] = keys_[i];
    }
}

bool Window::real_mouse_counts() const {
    return !background_mode() && !spectator_ && !ignore_mouse_;
}

void Window::mouse_at(int x, int y) {
    // Windows reports a move also when something else changed under a resting pointer.
    if (!mouse_.inside || x != mouse_.x || y != mouse_.y) mouse_.moved = true;
    mouse_.x = x;
    mouse_.y = y;
    mouse_.inside = x >= 0 && y >= 0 && x < width_ && y < height_;
}

void Window::mouse_gone() {
    mouse_.inside = mouse_.moved = mouse_.clicked = false;
}

void Window::inject_mouse(int x, int y, bool click) {
    mouse_at(x, y);
    if (click) mouse_.clicked = true;
}

void Window::set_own_pointer(bool on) {
    own_pointer_ = on;
    show_system_pointer();
}

// SDL counts nothing: one place decides, for the race (captured) and for the menu (own pointer).
void Window::show_system_pointer() {
    if (background_mode()) return;
    const int wanted = captured_ || own_pointer_ ? SDL_DISABLE : SDL_ENABLE;
    if (SDL_ShowCursor(SDL_QUERY) != wanted) SDL_ShowCursor(wanted);
}

void Window::real_mouse_at(int x, int y) {
    // Events come in points of the window, the menu counts pixels of the drawable.
    int w = 0, h = 0;
    SDL_GetWindowSize(sdl_window(hwnd_), &w, &h);
    if (w <= 0 || h <= 0) return;
    mouse_at(int(std::floor((x + 0.5) * width_ / w)), int(std::floor((y + 0.5) * height_ / h)));
}

void Window::inject_key(int vk, bool down) {
    if (down) {
        keys_[vk & 0xff] = true;
        if (vk == VK_ESCAPE && escape_closes_) closed_ = true;
    } else {
        release_key(vk & 0xff);
    }
}

void Window::inject_char(char c) {
    if (chars_.size() >= 64) chars_.erase(0, 1);
    chars_ += c;
}

void Window::handle_event(const void* ev) {
    const SDL_Event& e = *static_cast<const SDL_Event*>(ev);
    // Zuschauen (-showcase): echte Eingaben ändern nichts, Escape und Schließen beenden.
    const bool real_input = e.type == SDL_KEYDOWN || e.type == SDL_KEYUP || e.type == SDL_MOUSEBUTTONDOWN ||
                            e.type == SDL_MOUSEBUTTONUP || e.type == SDL_TEXTINPUT;
    if (spectator_ && real_input) {
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) closed_ = true;
        return;
    }
    switch (e.type) {
        case SDL_QUIT:
            closed_ = true;
            break;
        case SDL_WINDOWEVENT:
            if (e.window.windowID != id_) break;
            switch (e.window.event) {
                case SDL_WINDOWEVENT_CLOSE:
                    closed_ = true;
                    break;
                case SDL_WINDOWEVENT_SIZE_CHANGED:
                case SDL_WINDOWEVENT_RESIZED:
                    refresh_size();
                    update_capture();
                    break;
                case SDL_WINDOWEVENT_LEAVE:
                    if (real_mouse_counts()) mouse_gone();
                    break;
                case SDL_WINDOWEVENT_FOCUS_GAINED:
                    focused_ = true;
                    update_capture();
                    break;
                case SDL_WINDOWEVENT_FOCUS_LOST:
                    // Tasten nicht festhalten, deren Loslassen ein anderes Fenster bekommt (Alt nach Alt-Tab).
                    focused_ = false;
                    for (bool& k : keys_) k = false;
                    for (bool& k : stale_) k = false;
                    mouse_gone();
                    update_capture();
                    break;
                default:
                    break;
            }
            break;
        case SDL_KEYDOWN: {
            const SDL_Keycode sym = e.key.keysym.sym;
            const bool alt = (e.key.keysym.mod & (KMOD_ALT | KMOD_GUI)) != 0;
            if ((sym == SDLK_RETURN || sym == SDLK_KP_ENTER) && alt) {
                // Alt+Enter (auf dem Mac auch Cmd+Enter): umschalten, nicht als Eingabetaste melden.
                if (!e.key.repeat) toggle_requested_ = true;
                break;
            }
            const int vk = re::sdl::vk_from_key(sym);
            if (vk > 0 && vk < 256) {
                keys_[vk] = true;
                if (vk == VK_ESCAPE && escape_closes_) closed_ = true;
            }
            // Zeichen für Texteingabe, die SDL_TEXTINPUT nicht liefert (wie WM_CHAR unter Windows).
            if (!e.key.repeat || vk == VK_BACK) {
                if (sym == SDLK_BACKSPACE) inject_char(8);
                if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER) inject_char(13);
                if (sym == SDLK_ESCAPE) inject_char(27);
            }
            break;
        }
        case SDL_KEYUP: {
            const int vk = re::sdl::vk_from_key(e.key.keysym.sym);
            if (vk > 0 && vk < 256) release_key(vk);
            break;
        }
        case SDL_TEXTINPUT:
            for (const char* p = e.text.text; *p; ++p)
                if (static_cast<unsigned char>(*p) < 0x80) inject_char(*p);  // ANSI wie unter Windows
            break;
        case SDL_MOUSEMOTION:
            if (e.motion.windowID == id_ && real_mouse_counts()) real_mouse_at(e.motion.x, e.motion.y);
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (e.button.windowID == id_ && e.button.button == SDL_BUTTON_LEFT && real_mouse_counts()) {
                real_mouse_at(e.button.x, e.button.y);
                mouse_.clicked = true;
            }
            if (e.button.button == SDL_BUTTON_LEFT) keys_[VK_LBUTTON] = true;
            if (e.button.button == SDL_BUTTON_RIGHT) keys_[VK_RBUTTON] = true;
            break;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT) release_key(VK_LBUTTON);
            if (e.button.button == SDL_BUTTON_RIGHT) release_key(VK_RBUTTON);
            break;
        default:
            break;
    }
}

void Window::place_sdl(int x, int y, int w, int h, bool bordered) {
    SDL_Window* win = sdl_window(hwnd_);
    SDL_SetWindowFullscreen(win, 0);
    SDL_SetWindowBordered(win, bordered ? SDL_TRUE : SDL_FALSE);
    const PixelScale scale(win);
    SDL_SetWindowSize(win, scale.points_x(w), scale.points_y(h));
    // Hintergrundmodus: jeder Modus bleibt ohne Anzeige (Fenster versteckt), nichts wird bewegt.
    if (!background_mode()) SDL_SetWindowPosition(win, x, y);
    SDL_PumpEvents();
    refresh_size();
    update_capture();
}

void Window::set_windowed(int client_width, int client_height) {
    int mw = 0, mh = 0;
    work_area(mw, mh);
    SDL_Rect usable = {};
    SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(sdl_window(hwnd_)), &usable);
    const PixelScale scale(sdl_window(hwnd_));
    const int x = usable.x + (client_width < mw ? scale.points_x((mw - client_width) / 2) : 0);
    const int y = usable.y + (client_height < mh ? scale.points_y((mh - client_height) / 2) : 0);
    place_sdl(x, y, client_width, client_height, true);
}

void Window::set_borderless() {
    // Randlos über den ganzen Monitor (SDL_WINDOW_FULLSCREEN_DESKTOP: kein Moduswechsel, auf dem Mac ein Space).
    SDL_Window* win = sdl_window(hwnd_);
    if (background_mode()) return;  // Hintergrundmodus: nur aufzeichnen, nie anwenden
    SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_PumpEvents();
    refresh_size();
    update_capture();
}

void Window::set_popup(int w, int h) {
    place_sdl(0, 0, w, h, false);
}

bool Window::minimized() const {
    // Im Hintergrundmodus wird immer gezeichnet, auch wenn etwas das Fenster verkleinert hat.
    return (SDL_GetWindowFlags(sdl_window(hwnd_)) & SDL_WINDOW_MINIMIZED) != 0 && !background_mode();
}

void Window::work_area(int& w, int& h) const {
    SDL_Rect r = {};
    if (SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(sdl_window(hwnd_)), &r) != 0) r = {0, 0, 1024, 768};
    const PixelScale scale(sdl_window(hwnd_));
    w = int(r.w * scale.x);
    h = int(r.h * scale.y);
}

void Window::monitor_size(int& w, int& h) const {
    SDL_Rect r = {};
    if (SDL_GetDisplayBounds(SDL_GetWindowDisplayIndex(sdl_window(hwnd_)), &r) != 0) r = {0, 0, 1024, 768};
    const PixelScale scale(sdl_window(hwnd_));
    w = int(r.w * scale.x);
    h = int(r.h * scale.y);
}

void Window::frame_size(int& w, int& h) {
    // Die Titelleiste liegt auf dem Mac außerhalb der Zeichenfläche und ist schmal (rund 28 Punkte); SDL kennt den
    // Wert erst nach dem Anlegen des Fensters. Das Fenster wird unter Windows gleich groß geplant.
    w = 0;
    h = 56;
}

void Window::primary_work_area(int& w, int& h) {
    init_video_once();
    SDL_Rect r = {0, 0, 1024, 768};
    SDL_GetDisplayUsableBounds(0, &r);
    const PixelScale scale = main_display_scale();
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
    w = int(r.w * scale.x);
    h = int(r.h * scale.y);
}

void Window::set_mouse_capture(bool want) {
    want_capture_ = want;
    update_capture();
}

bool Window::capture_decision(bool want, bool background, bool foreground, bool minimized, bool moving) {
    return want && !background && foreground && !minimized && !moving;
}

RECT Window::client_screen_rect() const {
    if (!hwnd_) return {0, 0, 0, 0};
    int x = 0, y = 0;
    SDL_GetWindowPosition(sdl_window(hwnd_), &x, &y);
    const PixelScale scale(sdl_window(hwnd_));
    const int left = int(std::lround(x * scale.x)), top = int(std::lround(y * scale.y));
    return {left, top, left + width_, top + height_};
}

void Window::update_capture() {
    if (!hwnd_) return;
    SDL_Window* win = sdl_window(hwnd_);
    const bool foreground = focused_ && (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const bool minimized = (SDL_GetWindowFlags(win) & SDL_WINDOW_MINIMIZED) != 0;
    const bool active = capture_decision(want_capture_, background_mode(), foreground, minimized, moving_);
    if (active) {
        SDL_SetWindowGrab(win, SDL_TRUE);  // in der Zeichenfläche halten
        captured_ = true;
    } else if (captured_) {
        SDL_SetWindowGrab(win, SDL_FALSE);
        captured_ = false;
    }
    show_system_pointer();
}

void Window::show_tile(int x, int y, int w, int h) {
    SDL_Window* win = sdl_window(hwnd_);
    const PixelScale scale(win);
    SDL_SetWindowPosition(win, scale.points_x(x), scale.points_y(y));
    SDL_SetWindowSize(win, scale.points_x(w), scale.points_y(h));
    SDL_ShowWindow(win);
    visible_ = true;
    refresh_size();
}

}  // namespace nfsu
