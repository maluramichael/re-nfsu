#pragma once
// Thin platform boundary between the OpenGL backend and the window system: gl_context_sdl.cpp (macOS, Linux) and
// gl_context_win32.cpp.
#include <string>

namespace nfsu::platform {

struct GlContextInfo {
    bool available = false;
    int drawable_width = 0;
    int drawable_height = 0;
};

// Extra description of the display stack for the GPU log (SDL platform/video driver, session type,
// SDL version and kernel). Filled once at startup, not per frame.
struct GlPlatformInfo {
    std::string platform;
    std::string video_driver;
    std::string session_type;
    std::string display;
    std::string wayland_display;
    std::string sdl_version;
    std::string kernel;
};

GlContextInfo current_gl_context();
GlPlatformInfo gl_platform_info();
void* gl_proc_address(const char* name);
// Creates a context for a native window handle and makes it current. Returns an opaque handle or null.
void* gl_create_context(void* window_handle);
void gl_destroy_context(void* context);
// Copies the current swap chain to the window, skipping hidden windows (headless runs read the back buffer instead).
void gl_present();
// Waits for the screen between frames (VSync) or presents immediately.
void gl_set_swap_interval(bool enabled);
bool gl_current_window_hidden();

}  // namespace nfsu::platform
