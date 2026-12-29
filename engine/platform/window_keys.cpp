// The state of the keys, the same on every platform. window_win32.cpp and window_sdl.cpp feed it.
#include "platform/window.h"

namespace nfsu {

// Whether this change of a key is its second one within a pump_messages. Notes the first one.
bool Window::must_wait(int virtual_key, bool down) {
    if (keys_[virtual_key] == down) return false;
    if (changed_keys_[size_t(virtual_key)]) return true;
    changed_keys_[size_t(virtual_key)] = true;
    return false;
}

void Window::release_key(int virtual_key) {
    // Only what this window has seen as pressed (not the Enter of Alt+Enter).
    if (keys_[virtual_key] && !stale_[virtual_key]) released_[virtual_key] = true;
    keys_[virtual_key] = stale_[virtual_key] = false;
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

}  // namespace nfsu
