#include "platform/gl_context.h"

#include <SDL.h>
#include <sys/utsname.h>

#include <cstdlib>

namespace nfsu::platform {
namespace {

std::string env_value(const char* name) {
    const char* value = std::getenv(name);
    return value && *value ? std::string(value) : std::string();
}

}  // namespace

GlPlatformInfo gl_platform_info() {
    GlPlatformInfo info;
    if (const char* platform = SDL_GetPlatform()) info.platform = platform;
    if (const char* driver = SDL_GetCurrentVideoDriver()) info.video_driver = driver;
    info.session_type = env_value("XDG_SESSION_TYPE");
    info.display = env_value("DISPLAY");
    info.wayland_display = env_value("WAYLAND_DISPLAY");
    SDL_version version{};
    SDL_GetVersion(&version);
    info.sdl_version =
        std::to_string(version.major) + "." + std::to_string(version.minor) + "." + std::to_string(version.patch);
    if (const char* revision = SDL_GetRevision(); revision && *revision) {
        info.sdl_version += " rev ";
        info.sdl_version += revision;
    }
    struct utsname u{};
    if (uname(&u) == 0) info.kernel = std::string(u.sysname) + " " + u.release + " " + u.machine;
    return info;
}

GlContextInfo current_gl_context() {
    GlContextInfo info;
    SDL_GLContext context = SDL_GL_GetCurrentContext();
    if (!context) return info;
    info.available = true;
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (window) {
        SDL_GL_GetDrawableSize(window, &info.drawable_width, &info.drawable_height);
        if (info.drawable_width <= 0 || info.drawable_height <= 0)
            SDL_GetWindowSize(window, &info.drawable_width, &info.drawable_height);
    }
    return info;
}

void* gl_proc_address(const char* name) {
    return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
}

void* gl_create_context(void* window_handle) {
    auto* window = static_cast<SDL_Window*>(window_handle);
    if (!window) return nullptr;
    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context) return nullptr;
    SDL_GL_MakeCurrent(window, context);
    SDL_GL_SetSwapInterval(1);  // VSync by default, matching Direct3D 9
    return context;
}

void gl_destroy_context(void* context) {
    if (!context) return;
    if (SDL_Window* window = SDL_GL_GetCurrentWindow()) SDL_GL_MakeCurrent(window, nullptr);
    SDL_GL_DeleteContext(static_cast<SDL_GLContext>(context));
}

void gl_present() {
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (!window) return;
    if ((SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) != 0) return;
    SDL_GL_SwapWindow(window);
}

void gl_swap_buffers() {
    if (SDL_Window* window = SDL_GL_GetCurrentWindow()) SDL_GL_SwapWindow(window);
}

bool gl_current_window_hidden() {
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    return !window || (SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) != 0;
}

}  // namespace nfsu::platform
