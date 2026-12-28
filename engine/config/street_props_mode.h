#pragma once
// nfsu.ini street_props and the switch -street-props.
#include <optional>
#include <string>

namespace nfsu {

enum class StreetPropsMode {
    Original,  // what falls stays down
    ComeBack,  // stands again 2 s after it came to rest (own option)
    Off,       // no contact at all
};

inline const char* street_props_name(StreetPropsMode m) {
    if (m == StreetPropsMode::Off) return "off";
    return m == StreetPropsMode::ComeBack ? "return" : "original";
}

inline std::optional<StreetPropsMode> parse_street_props(const std::string& name) {
    for (const StreetPropsMode m : {StreetPropsMode::Original, StreetPropsMode::ComeBack, StreetPropsMode::Off})
        if (name == street_props_name(m)) return m;
    return std::nullopt;
}

}  // namespace nfsu
