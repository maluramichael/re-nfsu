#include "platform/gl_context.h"

#include <SDL.h>

namespace nfsu::platform {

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
