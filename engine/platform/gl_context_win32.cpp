// The OpenGL context of a Win32 window. opengl32.dll is loaded at run time: the program starts without it and draws
// with Direct3D 9 then, and the import table stays as Windows XP knows it.
#include <array>
#include <cstdint>
#include <memory>

#include "core/log.h"
#include "platform/gl_context.h"
#include "platform/os.h"

namespace nfsu::platform {
namespace {

// Values of WGL_ARB_create_context and WGL_ARB_create_context_profile.
constexpr int kContextMajorVersion = 0x2091;
constexpr int kContextMinorVersion = 0x2092;
constexpr int kContextProfileMask = 0x9126;
constexpr int kContextCoreProfile = 0x0001;

struct Wgl {
    HMODULE dll = nullptr;
    HGLRC(WINAPI* create_context)(HDC) = nullptr;
    BOOL(WINAPI* delete_context)(HGLRC) = nullptr;
    BOOL(WINAPI* make_current)(HDC, HGLRC) = nullptr;
    HDC(WINAPI* current_dc)() = nullptr;
    PROC(WINAPI* proc_address)(LPCSTR) = nullptr;

    template <class Function>
    bool load(Function& out, const char* name) const {
        // NOLINTNEXTLINE(bugprone-casting-through-void): through void* for GetProcAddress, otherwise C4191
        out = reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(dll, name)));
        return out != nullptr;
    }
    // The DLL stays loaded until the process ends, like d3d9.dll.
    bool open() {
        if (!dll) dll = LoadLibraryA("opengl32.dll");
        return dll && load(create_context, "wglCreateContext") && load(delete_context, "wglDeleteContext") &&
               load(make_current, "wglMakeCurrent") && load(current_dc, "wglGetCurrentDC") &&
               load(proc_address, "wglGetProcAddress");
    }
};

Wgl& wgl() {
    static Wgl functions;
    return functions;
}

template <class Function>
Function extension(const char* name) {
    return reinterpret_cast<Function>(gl_proc_address(name));
}

struct WindowContext {
    HWND window = nullptr;
    HDC dc = nullptr;
    HGLRC context = nullptr;

    explicit WindowContext(HWND w) : window(w), dc(GetDC(w)) {}
    ~WindowContext() {
        if (context && wgl().make_current && wgl().delete_context) {
            wgl().make_current(nullptr, nullptr);
            wgl().delete_context(context);
        }
        if (dc) ReleaseDC(window, dc);
    }
    WindowContext(const WindowContext&) = delete;
    WindowContext& operator=(const WindowContext&) = delete;
    WindowContext(WindowContext&&) = delete;
    WindowContext& operator=(WindowContext&&) = delete;

    // Windows takes a pixel format once per window. The game draws into targets of its own, so any one with 32 bit
    // colour and two buffers will do.
    bool choose_pixel_format() const {
        if (GetPixelFormat(dc) != 0) return true;
        PIXELFORMATDESCRIPTOR format = {};
        format.nSize = sizeof(format);
        format.nVersion = 1;
        format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        format.iPixelType = PFD_TYPE_RGBA;
        format.cColorBits = 32;
        const int index = ChoosePixelFormat(dc, &format);
        return index != 0 && SetPixelFormat(dc, index, &format) != FALSE;
    }

    // The function that makes a core context comes from the driver, which answers only inside a context. Ask for 4.1
    // first and fall back to 3.3, the minimum the renderer needs.
    bool create_core() {
        context = wgl().create_context(dc);
        if (!context || !wgl().make_current(dc, context)) return false;
        using CreateContext = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
        const auto create = extension<CreateContext>("wglCreateContextAttribsARB");
        if (!create) return false;
        constexpr std::array<int, 7> kCore41 = {kContextMajorVersion, 4, kContextMinorVersion, 1, kContextProfileMask,
                                                kContextCoreProfile,  0};
        constexpr std::array<int, 7> kCore33 = {kContextMajorVersion, 3, kContextMinorVersion, 3, kContextProfileMask,
                                                kContextCoreProfile,  0};
        HGLRC core = create(dc, nullptr, kCore41.data());
        if (!core) {
            log_line("OpenGL: 4.1 core context refused, asking for 3.3");
            core = create(dc, nullptr, kCore33.data());
        }
        if (!core) return false;
        wgl().make_current(nullptr, nullptr);
        wgl().delete_context(context);
        context = core;
        return wgl().make_current(dc, context) != FALSE;
    }
};

HWND current_window() {
    HDC dc = wgl().current_dc ? wgl().current_dc() : nullptr;
    return dc ? WindowFromDC(dc) : nullptr;
}

}  // namespace

GlPlatformInfo gl_platform_info() {
    GlPlatformInfo info;
    info.platform = "Windows";
    info.video_driver = "wgl";
    return info;
}

GlContextInfo current_gl_context() {
    GlContextInfo info;
    RECT area = {};
    HWND window = current_window();
    if (!window || !GetClientRect(window, &area)) return info;
    info.available = true;
    info.drawable_width = area.right;
    info.drawable_height = area.bottom;
    return info;
}

void* gl_proc_address(const char* name) {
    // The driver knows everything after OpenGL 1.1, the DLL the rest. Some drivers answer 1, 2, 3 or -1 for "no".
    void* address = reinterpret_cast<void*>(wgl().proc_address(name));
    const auto value = reinterpret_cast<intptr_t>(address);
    if (value >= -1 && value <= 3) address = reinterpret_cast<void*>(GetProcAddress(wgl().dll, name));
    return address;
}

void gl_set_swap_interval(bool enabled) {
    using SwapInterval = BOOL(WINAPI*)(int);
    if (const auto swap_interval = extension<SwapInterval>("wglSwapIntervalEXT")) swap_interval(enabled ? 1 : 0);
}

void* gl_create_context(void* window_handle) {
    auto* window = static_cast<HWND>(window_handle);
    if (!window || !wgl().open()) return nullptr;
    auto made = std::make_unique<WindowContext>(window);
    if (!made->dc || !made->choose_pixel_format() || !made->create_core()) {
        log_line("OpenGL: no 3.3 core context (error %lu)", GetLastError());
        return nullptr;
    }
    gl_set_swap_interval(true);  // as Direct3D 9
    return made.release();
}

void gl_destroy_context(void* context) {
    const std::unique_ptr<WindowContext> owned(static_cast<WindowContext*>(context));
}

void gl_present() {
    if (!gl_current_window_hidden()) SwapBuffers(wgl().current_dc());
}

bool gl_current_window_hidden() {
    HWND window = current_window();
    return !window || !IsWindowVisible(window);
}

}  // namespace nfsu::platform
