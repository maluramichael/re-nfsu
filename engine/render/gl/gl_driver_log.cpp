#include "render/gl/gl_driver_log.h"

#include <cstdlib>
#include <string>
#include <string_view>

#include "core/log.h"
#include "platform/gl_context.h"

namespace nfsu::render::gl {
namespace {

std::string extract_mesa_version(const std::string& text) {
    const size_t at = text.find("Mesa ");
    if (at == std::string::npos) return {};
    const size_t start = at + 5;
    const size_t end = text.find_first_of(" )", start);
    return text.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

void log_platform() {
    const platform::GlPlatformInfo p = platform::gl_platform_info();
    std::string line = "GL platform: platform=" + p.platform + " video_driver=" + p.video_driver;
    if (p.video_driver == "x11" && p.session_type == "wayland") line += " (XWayland)";
    line += " session=" + (p.session_type.empty() ? std::string("-") : p.session_type);
    line += " sdl=" + p.sdl_version;
    if (!p.kernel.empty()) line += " kernel=" + p.kernel;
    if (!p.display.empty()) line += " DISPLAY=" + p.display;
    if (!p.wayland_display.empty()) line += " WAYLAND_DISPLAY=" + p.wayland_display;
    log_line("%s", line.c_str());
}

void log_context(const GlApi& gl) {
    const auto str = [&](GLenum name) {
        const char* s = reinterpret_cast<const char*>(gl.glGetString(name));
        return std::string(s ? s : "?");
    };
    const std::string vendor = str(GL_VENDOR);
    const std::string renderer = str(GL_RENDERER);
    const std::string version = str(GL_VERSION);
    const std::string glsl = str(GL_SHADING_LANGUAGE_VERSION);
    log_line("GL context: vendor=%s renderer=%s version=%s glsl=%s", vendor.c_str(), renderer.c_str(), version.c_str(),
             glsl.c_str());
    const std::string mesa =
        extract_mesa_version(version).empty() ? extract_mesa_version(renderer) : extract_mesa_version(version);
    if (!mesa.empty())
        log_line("GL driver: mesa=%s", mesa.c_str());
    else
        log_line("GL driver: version=%s", version.c_str());
}

void log_limits(const GlApi& gl) {
    const auto limit = [&](GLenum name) {
        GLint value = 0;
        gl.glGetIntegerv(name, &value);
        return int(value);
    };
    GLint max_viewport[2] = {};
    gl.glGetIntegerv(GL_MAX_VIEWPORT_DIMS, max_viewport);
    log_line(
        "GL limits: max_texture=%d max_cube=%d tex_units=%d ubo_size=%d ubo_bindings=%d vertex_uniforms=%d "
        "fragment_uniforms=%d max_samples=%d max_renderbuffer=%d max_viewport=%dx%d",
        limit(GL_MAX_TEXTURE_SIZE), limit(GL_MAX_CUBE_MAP_TEXTURE_SIZE), limit(GL_MAX_TEXTURE_IMAGE_UNITS),
        limit(GL_MAX_UNIFORM_BLOCK_SIZE), limit(GL_MAX_UNIFORM_BUFFER_BINDINGS),
        limit(GL_MAX_VERTEX_UNIFORM_COMPONENTS), limit(GL_MAX_FRAGMENT_UNIFORM_COMPONENTS), limit(GL_MAX_SAMPLES),
        limit(GL_MAX_RENDERBUFFER_SIZE), int(max_viewport[0]), int(max_viewport[1]));
}

void log_extensions(const GlApi& gl) {
    int extension_count = 0, s3tc = 0, anisotropic = 0, debug_output = 0;
    GLint num = 0;
    if (gl.glGetStringi) gl.glGetIntegerv(GL_NUM_EXTENSIONS, &num);
    if (num > 0) extension_count = num;
    for (GLint i = 0; i < num; ++i) {
        const char* name = reinterpret_cast<const char*>(gl.glGetStringi(GL_EXTENSIONS, GLuint(i)));
        if (!name) continue;
        const std::string_view ext = name;
        if (ext == "GL_EXT_texture_compression_s3tc" || ext == "GL_ARB_texture_compression_s3tc")
            s3tc = 1;
        else if (ext == "GL_EXT_texture_filter_anisotropic" || ext == "GL_ARB_texture_filter_anisotropic")
            anisotropic = 1;
        else if (ext == "GL_KHR_debug")
            debug_output = 1;
    }
    log_line("GL extensions: count=%d s3tc=%d anisotropic=%d debug_output=%d", extension_count, s3tc, anisotropic,
             debug_output);
}

void log_overrides() {
    constexpr const char* kOverrideNames[] = {
        "MESA_GL_VERSION_OVERRIDE",
        "MESA_GLSL_VERSION_OVERRIDE",
        "MESA_LOADER_DRIVER_OVERRIDE",
        "GALLIUM_DRIVER",
        "LIBGL_ALWAYS_SOFTWARE",
        "DRI_PRIME",
        "RADV_DEBUG",
        "SDL_VIDEODRIVER",
        "SDL_VIDEO_X11_FORCE_EGL",
        "NFSU_GL_DEBUG",
        "NFSU_GL_PROFILE",
    };
    std::string overrides;
    for (const char* name : kOverrideNames) {
        const char* value = std::getenv(name);
        if (!value || !*value) continue;
        if (!overrides.empty()) overrides += " ";
        overrides += std::string(name) + "=" + value;
    }
    if (!overrides.empty()) log_line("GL overrides: %s", overrides.c_str());
}

}  // namespace

void log_driver_once(const GlApi& gl) {
    static bool logged = false;
    if (logged) return;
    logged = true;
    log_platform();
    log_context(gl);
    log_limits(gl);
    log_extensions(gl);
    log_overrides();
}

}  // namespace nfsu::render::gl
