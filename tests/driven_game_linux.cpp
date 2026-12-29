// DrivenGame with X11 key events, sent to the hidden window of the program.
#include "driven_game.h"

#include <cstdlib>
#include <stdexcept>

#include "gfx/device.h"
#include "hidden_game.h"
#include "platform/os.h"

// Last: X11 defines macros with common names (None, Bool, Status).
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>

namespace nfsu::test {
namespace {

struct CloseDisplay {
    void operator()(Display* display) const { XCloseDisplay(display); }
};
struct FreeX {
    void operator()(void* data) const { XFree(data); }
};

// Stays open to the end of the tests: Xvfb starts anew when its last client leaves and refuses connections meanwhile.
Display* shared_display() {
    static std::unique_ptr<Display, CloseDisplay> display;
    if (!display) display.reset(XOpenDisplay(nullptr));
    if (!display) throw NoDeviceError("no X11 display");
    return display.get();
}

KeySym keysym_of(int vk) {
    switch (vk) {
        case VK_F10:
            return XK_F10;
        case VK_PRIOR:
            return XK_Prior;
        case VK_UP:
            return XK_Up;
        case VK_DOWN:
            return XK_Down;
        case VK_LEFT:
            return XK_Left;
        case VK_RETURN:
            return XK_Return;
        case VK_BACK:
            return XK_BackSpace;
        default:
            throw std::runtime_error("no X11 key for virtual key " + std::to_string(vk));
    }
}

// SDL writes the process into the property _NET_WM_PID of its window.
bool belongs_to(Display* display, ::Window window, pid_t process) {
    Atom type = 0;
    int format = 0;
    unsigned long count = 0, rest = 0;
    unsigned char* data = nullptr;
    XGetWindowProperty(display, window, XInternAtom(display, "_NET_WM_PID", False), 0, 1, False, XA_CARDINAL, &type,
                       &format, &count, &rest, &data);
    const std::unique_ptr<unsigned char, FreeX> owned(data);
    // Xlib hands out 32 bit values as long.
    return data && format == 32 && count == 1 && *reinterpret_cast<const long*>(data) == long(process);
}

// 0 if the program has no window (yet).
::Window window_of(Display* display, pid_t process) {
    ::Window root = 0, parent = 0, *children = nullptr;
    unsigned count = 0;
    if (!XQueryTree(display, DefaultRootWindow(display), &root, &parent, &children, &count)) return 0;
    const std::unique_ptr<::Window, FreeX> owned(children);
    for (unsigned i = 0; i < count; ++i)
        if (belongs_to(display, children[i], process)) return children[i];
    return 0;
}

std::filesystem::path program_folder(const TempFolder& folder) {
    return folder.file("game");
}

}  // namespace

struct DrivenGame::Impl {
    Display* display = shared_display();
    std::unique_ptr<HiddenGame> game;
    Time time = 1;
};

DrivenGame::DrivenGame(const TempFolder& folder, const std::vector<std::string>& arguments, Cheats cheats)
    : impl_(std::make_unique<Impl>()), log_path_((program_folder(folder) / "nfsu.log").string()) {
    setenv("NFSU_MENU_TEST", cheats == Cheats::On ? "cheats" : "1", 1);
    impl_->game = std::make_unique<HiddenGame>(program_folder(folder), arguments);
    unsetenv("NFSU_MENU_TEST");
}

DrivenGame::~DrivenGame() = default;

bool DrivenGame::running() const {
    return impl_->game->running();
}

void DrivenGame::send(int vk, KeyState state) const {
    Display* display = impl_->display;
    const ::Window window = window_of(display, impl_->game->pid());
    if (!window) return;
    XEvent event = {};
    event.xkey.type = state == KeyState::Down ? KeyPress : KeyRelease;
    event.xkey.display = display;
    event.xkey.window = window;
    event.xkey.root = DefaultRootWindow(display);
    event.xkey.same_screen = True;
    event.xkey.keycode = XKeysymToKeycode(display, keysym_of(vk));
    // SDL takes a release and a press within 2 ms for the repetition of a held key.
    constexpr Time kStepMs = 10;
    event.xkey.time = impl_->time += kStepMs;
    XSendEvent(display, window, True, state == KeyState::Down ? KeyPressMask : KeyReleaseMask, &event);
    XSync(display, False);
}

}  // namespace nfsu::test
