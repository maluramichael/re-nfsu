#pragma once
// How the picture looks: as in the original, or with what newer graphics cards can do on top (docs/enhanced-look.md).
// On its own, so that nfsu.ini and the launcher need nothing else of the renderer.
#include <array>
#include <optional>
#include <string_view>

namespace nfsu::render {

enum class Look { Original, Enhanced };

// The names in nfsu.ini and of -look, in the order of the enum.
inline constexpr std::array<const char*, 2> kLookNames = {"original", "enhanced"};

constexpr const char* look_name(Look look) {
    return kLookNames[static_cast<size_t>(look)];
}

inline std::optional<Look> parse_look(std::string_view name) {
    for (const Look look : {Look::Original, Look::Enhanced})
        if (name == look_name(look)) return look;
    return std::nullopt;
}

// Edges of the off-screen pictures (road reflection, car cube map, rear view mirror) against the original.
constexpr int picture_scale(Look look) {
    return look == Look::Enhanced ? 4 : 1;
}

}  // namespace nfsu::render
