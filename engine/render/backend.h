#pragma once
// Which graphics API draws. On its own, so that nfsu.ini and the launcher need nothing else of the renderer.
#include <array>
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

}  // namespace nfsu::render
