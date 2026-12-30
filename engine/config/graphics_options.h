#pragma once
// Graphics options for world and car rendering, as in the original: the switch block at 0x700e70.. written by
// GraphicsQuality_Set 0x410ed0 (level 0..3) and Screen_PC_Customize_Graphics::ApplyOptionsToGlobals 0x416a40
// (individual switches). Plain data without Direct3D/OpenGL so presets, ini keys and tests need no device.
#include <optional>
#include <string>
#include <vector>

namespace nfsu {

// Defaults equal GraphicsQuality_Set(3): everything on, which the original picks on a fast machine.
struct GraphicsSettings {
    int car_reflection = 3;         // [0x700e74] g_ReflectionQuality: 0 off, 1 one face/frame, 2 three faces, 3 all six
    bool world_env_map = true;      // [0x700e78] world sections drawn into the car reflection cube
    int car_shadow = 2;             // [0x700e7c] car shadow: 0 off, 1 blob, 2 blob + SHADOWRAMP outline
    int headlights = 1;             // [0x700e80] HEADLIGHTS
    bool car_geometry = true;       // [0x700eb4] car geometry detail
    bool crowds = true;             // [0x700e8c] Crowds
    int road_reflection = 2;        // [0x700e90] ROADREFLECTION: 0 off, 1 world, 2 world and cars
    bool light_streaks = true;      // [0x700e9c] LIGHTSTREAKS (Light Trails)
    bool light_glow = true;         // [0x700ea0] LIGHTGLOW (Light Glow, flares)
    bool texture_animation = true;  // [0x700ea4] Animated Texture
    bool particles = true;          // [0x700ea8] Particle System
    bool motion_blur = true;        // [0x700e98] MOTIONBLUR
    int world_detail = 3;           // [0x700eb0] World Geometry Detail: 1..3, below 2 is low detail
};

bool operator==(const GraphicsSettings& a, const GraphicsSettings& b);
inline bool operator!=(const GraphicsSettings& a, const GraphicsSettings& b) {
    return !(a == b);
}

// GraphicsQuality_Set 0x410ed0: level 0..3 (gGraphicsQualityLevel 0x736334) sets the block.
//   0: everything off, 1: particles with world reflection, 2: headlights, shadows and car reflection,
//   3: motion blur and light trails on top.
GraphicsSettings graphics_preset(int level);

// Level 0..3 matching the values, otherwise -1 (custom mix as made on the graphics screen 0x416a40).
int graphics_preset_level(const GraphicsSettings& g);

// Names for ini and logs. The original menu only names "low", "medium" and "high"; the fourth internal level
// (motion blur and light trails on top) is the default of GraphicsQuality_AutoDetect 0x410a00.
constexpr int kGraphicsPresetCount = 4;
const char* graphics_preset_name(int level);         // low, medium, high, ultra; nullptr outside 0..3
int parse_graphics_preset(const std::string& name);  // -1 if unknown
const char* road_reflection_name(int value);         // off, world, world+cars; nullptr outside 0..2
int parse_road_reflection(const std::string& name);  // -1 if unknown

// Keys in nfsu.ini (gfx_*): one list for settings and spelling checks.
const std::vector<const char*>& graphics_keys();
bool is_graphics_key(const std::string& key);
// Ini value of a key; nullopt if the key is unknown.
std::optional<std::string> graphics_key_value(const GraphicsSettings& g, const std::string& key);
// Sets a key from its ini value; false if the key is unknown or the value is invalid.
bool set_graphics_key(GraphicsSettings& g, const std::string& key, const std::string& value);

}  // namespace nfsu
