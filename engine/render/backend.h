#pragma once
// Which graphics API draws. On its own, so that nfsu.ini and the launcher need nothing else of the renderer.
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace nfsu::render {

enum class Backend { Auto, Direct3D9, OpenGl };

// The names in nfsu.ini and of -renderer, in the order of the enum.
inline constexpr std::array<const char*, 3> kBackendNames = {"auto", "d3d9", "opengl"};

constexpr const char* backend_name(Backend backend) {
    return kBackendNames[static_cast<size_t>(backend)];
}

inline std::optional<Backend> parse_backend(std::string_view name) {
    for (const Backend backend : {Backend::Auto, Backend::Direct3D9, Backend::OpenGl})
        if (name == backend_name(backend)) return backend;
    return std::nullopt;
}

// Display name for options, dialogs and notices (the names in nfsu.ini stay lower case).
constexpr const char* backend_label(Backend backend) {
    switch (backend) {
        case Backend::Auto:
            return "Automatic";
        case Backend::Direct3D9:
            return "Direct3D 9";
        case Backend::OpenGl:
            return "OpenGL";
    }
    return "";
}

// True when the backend's sources were compiled into this game (engine/CMakeLists.txt sets NFSU_RENDER_*).
constexpr bool backend_built(Backend backend) {
#ifdef NFSU_RENDER_D3D9
    if (backend == Backend::Direct3D9) return true;
#endif
#ifdef NFSU_RENDER_OPENGL
    if (backend == Backend::OpenGl) return true;
#endif
    return false;
}

struct BuiltBackends {
    std::array<Backend, 2> data{};
    size_t count = 0;
    const Backend* begin() const { return data.data(); }
    const Backend* end() const { return data.data() + count; }
};

// The concrete backends that are in this build. Direct3D 9 first where it exists: Automatic means it there.
constexpr BuiltBackends built_backends() {
    BuiltBackends out;
#ifdef NFSU_RENDER_D3D9
    out.data[out.count++] = Backend::Direct3D9;
#endif
#ifdef NFSU_RENDER_OPENGL
    out.data[out.count++] = Backend::OpenGl;
#endif
    return out;
}

// What Automatic resolves to in this build (Direct3D 9 if built in, else OpenGL).
constexpr Backend default_backend() {
    const BuiltBackends out = built_backends();
    return out.count > 0 ? out.data[0] : Backend::OpenGl;
}

// Concrete backend of a configured value. An explicit backend that is not built in gives way to the default.
constexpr Backend effective_backend(Backend requested) {
    if (requested != Backend::Auto && backend_built(requested)) return requested;
    return default_backend();
}

}  // namespace nfsu::render
