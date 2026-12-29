#pragma once
// How bright the finished picture is: as the original draws it, or bent like the output of the Xbox 360
// (fx/console_gamma.h). On its own, so that nfsu.ini and the launcher need nothing else of the renderer.
#include <array>
#include <optional>
#include <string_view>

namespace nfsu::render {

enum class Gamma { Original, Console };

// The names in nfsu.ini and of -gamma, in the order of the enum.
inline constexpr std::array<const char*, 2> kGammaNames = {"original", "console"};

constexpr const char* gamma_name(Gamma gamma) {
    return kGammaNames[static_cast<size_t>(gamma)];
}

inline std::optional<Gamma> parse_gamma(std::string_view name) {
    for (const Gamma gamma : {Gamma::Original, Gamma::Console})
        if (name == gamma_name(gamma)) return gamma;
    return std::nullopt;
}

}  // namespace nfsu::render
