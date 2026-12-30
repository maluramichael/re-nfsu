#pragma once
// How the game asks for a graphics device and what opening it reports back.
#include <string>

#include "render/backend.h"
#include "render/look.h"

namespace nfsu::render {

struct DeviceDesc {
    void* window = nullptr;  // HWND or SDL_Window*
    int width = 0;
    int height = 0;
    Backend backend = Backend::Auto;  // Auto: the default backend of this build (Direct3D 9 where built in)
    bool allow_null = false;          // without a graphics device take one that draws nothing (unattended runs)
    Look look = Look::Original;
    Reflections reflections = Reflections::Screen;
    bool vsync = true;  // wait for the screen between frames
};

// What happened while opening the device: requested (possibly Auto), preferred concrete backend, the one that
// actually draws, and why a fallback to another built backend was needed.
struct DeviceStartup {
    Backend requested = Backend::Auto;
    Backend preferred = Backend::Auto;
    Backend used = Backend::Auto;
    bool fell_back = false;
    std::string reason;
};

}  // namespace nfsu::render
