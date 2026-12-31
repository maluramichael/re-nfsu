#include "config/graphics_options.h"

#include <algorithm>

namespace nfsu {
namespace {

constexpr const char* kPresetNames[kGraphicsPresetCount] = {"low", "medium", "high", "ultra"};
constexpr const char* kRoadReflectionNames[3] = {"off", "world", "world+cars"};

bool parse_level(const std::string& text, int min, int max, int& out) {
    if (text.size() != 1 || text[0] < char('0' + min) || text[0] > char('0' + max)) return false;
    out = text[0] - '0';
    return true;
}

bool parse_flag(const std::string& text, bool& out) {
    if (text != "0" && text != "1") return false;
    out = text == "1";
    return true;
}

std::optional<std::string> number(int value) {
    return std::to_string(value);
}

std::optional<std::string> flag(bool value) {
    return value ? "1" : "0";
}

struct GraphicsKey {
    const char* name;
    std::optional<std::string> (*value)(const GraphicsSettings&);
    bool (*set)(GraphicsSettings&, const std::string&);
};

const GraphicsKey key_table[] = {
    {"gfx_car_reflection", [](const GraphicsSettings& g) { return number(g.car_reflection); },
     [](GraphicsSettings& g, const std::string& v) { return parse_level(v, 0, 3, g.car_reflection); }},
    {"gfx_world_env_map", [](const GraphicsSettings& g) { return flag(g.world_env_map); },
     [](GraphicsSettings& g, const std::string& v) { return parse_flag(v, g.world_env_map); }},
    {"gfx_car_shadow", [](const GraphicsSettings& g) { return number(g.car_shadow); },
     [](GraphicsSettings& g, const std::string& v) { return parse_level(v, 0, 2, g.car_shadow); }},
    {"gfx_headlights", [](const GraphicsSettings& g) { return number(g.headlights); },
     [](GraphicsSettings& g, const std::string& v) { return parse_level(v, 0, 1, g.headlights); }},
    {"gfx_car_geometry", [](const GraphicsSettings& g) { return flag(g.car_geometry); },
     [](GraphicsSettings& g, const std::string& v) { return parse_flag(v, g.car_geometry); }},
    {"gfx_crowds", [](const GraphicsSettings& g) { return flag(g.crowds); },
     [](GraphicsSettings& g, const std::string& v) { return parse_flag(v, g.crowds); }},
    {"gfx_road_reflection",
     [](const GraphicsSettings& g) {
         return std::optional<std::string>(road_reflection_name(std::clamp(g.road_reflection, 0, 2)));
     },
     [](GraphicsSettings& g, const std::string& v) {
         const int value = parse_road_reflection(v);
         if (value < 0) return false;
         g.road_reflection = value;
         return true;
     }},
    {"gfx_light_trails", [](const GraphicsSettings& g) { return flag(g.light_streaks); },
     [](GraphicsSettings& g, const std::string& v) { return parse_flag(v, g.light_streaks); }},
    {"gfx_light_glow", [](const GraphicsSettings& g) { return flag(g.light_glow); },
     [](GraphicsSettings& g, const std::string& v) { return parse_flag(v, g.light_glow); }},
    {"gfx_texture_animation", [](const GraphicsSettings& g) { return flag(g.texture_animation); },
     [](GraphicsSettings& g, const std::string& v) { return parse_flag(v, g.texture_animation); }},
    {"gfx_particles", [](const GraphicsSettings& g) { return flag(g.particles); },
     [](GraphicsSettings& g, const std::string& v) { return parse_flag(v, g.particles); }},
    {"gfx_motion_blur", [](const GraphicsSettings& g) { return flag(g.motion_blur); },
     [](GraphicsSettings& g, const std::string& v) { return parse_flag(v, g.motion_blur); }},
    {"gfx_world_detail", [](const GraphicsSettings& g) { return number(g.world_detail); },
     [](GraphicsSettings& g, const std::string& v) { return parse_level(v, 1, 3, g.world_detail); }},
};

}  // namespace

bool operator==(const GraphicsSettings& a, const GraphicsSettings& b) {
    return a.car_reflection == b.car_reflection && a.world_env_map == b.world_env_map && a.car_shadow == b.car_shadow &&
           a.headlights == b.headlights && a.car_geometry == b.car_geometry && a.crowds == b.crowds &&
           a.road_reflection == b.road_reflection && a.light_streaks == b.light_streaks &&
           a.light_glow == b.light_glow && a.texture_animation == b.texture_animation && a.particles == b.particles &&
           a.motion_blur == b.motion_blur && a.world_detail == b.world_detail;
}

GraphicsSettings graphics_preset(int level) {
    level = std::clamp(level, 0, kGraphicsPresetCount - 1);
    GraphicsSettings g;
    g.car_reflection = level;      // 0x700e74: 0, 1, 2, 3
    g.world_env_map = level >= 2;  // 0x700e78: 1 from level 2
    g.car_shadow = level >= 2 ? 2 : 1;
    g.headlights = level >= 2 ? 1 : 0;
    g.car_geometry = level >= 1;  // 0x700eb4: 1 from level 1
    g.crowds = level >= 2;        // 0x700e8c: 1 from level 2
    g.road_reflection = level == 0 ? 0 : level == 1 ? 1 : 2;
    g.light_streaks = level == 3;  // 0x700e9c: only level 3
    g.light_glow = true;           // 0x700ea0 is 1 at every level
    g.texture_animation = true;    // 0x700ea4 is 1 at every level
    g.particles = level >= 1;      // 0x700ea8: 1 from level 1
    g.motion_blur = level == 3;    // 0x700e98: only level 3
    g.world_detail = level >= 2 ? 3 : 1;
    return g;
}

int graphics_preset_level(const GraphicsSettings& g) {
    for (int level = 0; level < kGraphicsPresetCount; ++level)
        if (g == graphics_preset(level)) return level;
    return -1;
}

const char* graphics_preset_name(int level) {
    return level >= 0 && level < kGraphicsPresetCount ? kPresetNames[level] : nullptr;
}

int parse_graphics_preset(const std::string& name) {
    for (int level = 0; level < kGraphicsPresetCount; ++level)
        if (name == kPresetNames[level]) return level;
    return -1;
}

const char* road_reflection_name(int value) {
    return value >= 0 && value <= 2 ? kRoadReflectionNames[value] : nullptr;
}

int parse_road_reflection(const std::string& name) {
    for (int value = 0; value <= 2; ++value)
        if (name == kRoadReflectionNames[value]) return value;
    return -1;
}

const std::vector<const char*>& graphics_keys() {
    static const std::vector<const char*> keys = [] {
        std::vector<const char*> out;
        out.reserve(sizeof(key_table) / sizeof(key_table[0]));
        for (const GraphicsKey& k : key_table) out.push_back(k.name);
        return out;
    }();
    return keys;
}

bool is_graphics_key(const std::string& key) {
    for (const char* k : graphics_keys())
        if (key == k) return true;
    return false;
}

std::optional<std::string> graphics_key_value(const GraphicsSettings& g, const std::string& key) {
    for (const GraphicsKey& k : key_table)
        if (key == k.name) return k.value(g);
    return std::nullopt;
}

bool set_graphics_key(GraphicsSettings& g, const std::string& key, const std::string& value) {
    for (const GraphicsKey& k : key_table)
        if (key == k.name) return k.set(g, value);
    return false;
}

}  // namespace nfsu
