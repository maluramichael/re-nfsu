// Graphics screens on the original packages: PC_graphics.fng (Configure Graphics Card) and
// PC_customize_graphics.fng (Customize Display Settings). The package scripts draw the highlight, arrows, plus/minus
// and slider tracks; this file binds the rows to GraphicsSettings and keeps the segmented bars and on/off texts in
// step. Sources: Screen_PC_Graphics 0x414c40, Screen_PC_Customize_Graphics 0x4155b0 (Speed.exe 1.4).
#include "frontend/options_screens.h"

#include <algorithm>
#include <optional>
#include <string>

#include "frontend/display_sizes.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

constexpr bool kVisible = true;

// ---- PC_graphics.fng ----
// Top to bottom as laid out in the package (screen y grows downward).
constexpr const char* kGraphicsRows[] = {"ResolutionOption", "CardetailOption", "Customize", "DefaultSetting"};
constexpr int kGraphicsRowCount = int(sizeof(kGraphicsRows) / sizeof(kGraphicsRows[0]));
constexpr int kResolutionRow = 0;
constexpr int kDetailsRow = 1;
constexpr int kCustomizeRow = 2;
constexpr int kDefaultRow = 3;

int detail_value(const GraphicsSettings& g) {
    const int level = graphics_preset_level(g);
    if (level < 0) return 0;  // custom mix: no preset lit
    // Screen_PC_Graphics::Screen_PC_Graphics sets the slider to gGraphicsQualityLevel + 1, clamped to 1..3.
    return std::min(level + 1, 3);
}

std::string resolution_text(const DisplaySettings& d) {
    return d.width > 0 ? std::to_string(d.width) + " x " + std::to_string(d.height) : std::string("Automatic");
}

int resolution_index(const DisplaySettings& d) {
    for (int i = 0; i < kDisplaySizeCount; ++i)
        if (kDisplaySizes[i][0] == d.width && kDisplaySizes[i][1] == d.height) return i;
    return -1;
}

bool hit_any(const MenuMouse& mouse, const PackagePlayer& player, std::initializer_list<const char*> names) {
    for (const char* n : names)
        if (n && mouse.in_rect(player, n)) return true;
    return false;
}

// ---- PC_customize_graphics.fng ----
int get_car_reflection(const GraphicsSettings& g) {
    return g.car_reflection;
}
void set_car_reflection(GraphicsSettings& g, int v) {
    g.car_reflection = std::clamp(v, 0, 3);
}
int get_world_env(const GraphicsSettings& g) {
    return g.world_env_map ? 1 : 0;
}
void set_world_env(GraphicsSettings& g, int v) {
    g.world_env_map = v != 0;
}
int get_car_shadow(const GraphicsSettings& g) {
    return g.car_shadow;
}
void set_car_shadow(GraphicsSettings& g, int v) {
    g.car_shadow = std::clamp(v, 0, 2);
}
int get_headlights(const GraphicsSettings& g) {
    return g.headlights;
}
void set_headlights(GraphicsSettings& g, int v) {
    g.headlights = v != 0 ? 1 : 0;
}
int get_car_geometry(const GraphicsSettings& g) {
    return g.car_geometry ? 1 : 0;
}
void set_car_geometry(GraphicsSettings& g, int v) {
    g.car_geometry = v != 0;
}
int get_crowds(const GraphicsSettings& g) {
    return g.crowds ? 1 : 0;
}
void set_crowds(GraphicsSettings& g, int v) {
    g.crowds = v != 0;
}
int get_world_detail(const GraphicsSettings& g) {
    return g.world_detail;
}
void set_world_detail(GraphicsSettings& g, int v) {
    g.world_detail = std::clamp(v, 1, 3);
}
int get_road_reflection(const GraphicsSettings& g) {
    return g.road_reflection;
}
void set_road_reflection(GraphicsSettings& g, int v) {
    g.road_reflection = std::clamp(v, 0, 2);
}
int get_light_trails(const GraphicsSettings& g) {
    return g.light_streaks ? 1 : 0;
}
void set_light_trails(GraphicsSettings& g, int v) {
    g.light_streaks = v != 0;
}
int get_light_glow(const GraphicsSettings& g) {
    return g.light_glow ? 1 : 0;
}
void set_light_glow(GraphicsSettings& g, int v) {
    g.light_glow = v != 0;
}
int get_texture_animation(const GraphicsSettings& g) {
    return g.texture_animation ? 1 : 0;
}
void set_texture_animation(GraphicsSettings& g, int v) {
    g.texture_animation = v != 0;
}
int get_particles(const GraphicsSettings& g) {
    return g.particles ? 1 : 0;
}
void set_particles(GraphicsSettings& g, int v) {
    g.particles = v != 0;
}
int get_motion_blur(const GraphicsSettings& g) {
    return g.motion_blur ? 1 : 0;
}
void set_motion_blur(GraphicsSettings& g, int v) {
    g.motion_blur = v != 0;
}

struct RowBinding {
    const char* row;
    const char* label;
    const char* on_name;
    const char* off_name;
    const char* blocks;
    int blocks_count;
    int min;
    int max;
    const char* minus[3];
    const char* plus[3];
    int (*get)(const GraphicsSettings&);
    void (*set)(GraphicsSettings&, int);
};

const RowBinding kBindings[] = {
    {"car_env_option",
     "Carenvmap",
     nullptr,
     nullptr,
     "CarenvmapSlider_1_",
     3,
     0,
     3,
     {"Carenvmap_minus_button", "carenvmap_minus", nullptr},
     {"Carenvmap_plus_button", "carenvmap_plus", nullptr},
     get_car_reflection,
     set_car_reflection},
    {"world_env_option",
     "Worldenvmap",
     "on_option_02",
     "off_option_02",
     nullptr,
     0,
     0,
     1,
     {"worldenvmap_arrow_L", "worldenvmap_minus_button", nullptr},
     {"worldenvmap_arrow_R", "worldenvmap_plus_button", nullptr},
     get_world_env,
     set_world_env},
    {"car_shadow_option",
     "Carshadow",
     nullptr,
     nullptr,
     "car_shadow_Slider_1_",
     2,
     0,
     2,
     {"car_shadow_minus_button", "car_shadow_minus", nullptr},
     {"car_shadow_plus_button", "car_shadow_plus", nullptr},
     get_car_shadow,
     set_car_shadow},
    {"car_headlight_option",
     "Carheadlight",
     "on_option_04",
     "off_option_04",
     nullptr,
     0,
     0,
     1,
     {"carheadlight_arrow_L", "carheadlight_L_button", nullptr},
     {"carheadlight_arrow_R", "carheadlight_R_button", nullptr},
     get_headlights,
     set_headlights},
    {"car_geometry_option",
     "CarGeometryDetail",
     "on_option_13",
     "off_option_13",
     nullptr,
     0,
     0,
     1,
     {"cargeometry_arrow_L", "cargeometry_L_button", nullptr},
     {"cargeometry_arrow_R", "cargeometry_R_button", nullptr},
     get_car_geometry,
     set_car_geometry},
    {"crowds_option",
     "Crowds",
     "on_option_05",
     "off_option_05",
     nullptr,
     0,
     0,
     1,
     {"crowds_arrow_L", "crowds_L_button", nullptr},
     {"crowds_arrow_R", "crowds_R_button", nullptr},
     get_crowds,
     set_crowds},
    {"world_geometry_option",
     "WorldGeometryDetail",
     nullptr,
     nullptr,
     "WorldGeometrySlider_1_",
     3,
     1,
     3,
     {"WorldGeometry_minus_button", "worldgeometry_minus", nullptr},
     {"worldgeometry_plus_button", "worldgeometry_plus", nullptr},
     get_world_detail,
     set_world_detail},
    {"reflect_frequency_option",
     "Reflection_Frequency",
     nullptr,
     nullptr,
     "reflect_freq_Slider_1_",
     2,
     0,
     2,
     {"reflect_freq_minus_button", "reflect_freq_minus", nullptr},
     {"reflect_freq__plus_button", "reflect_freq_plus", nullptr},
     get_road_reflection,
     set_road_reflection},
    {"light_trails_option",
     "Light_trails",
     "on_option_07",
     "off_option_07",
     nullptr,
     0,
     0,
     1,
     {"light_trails_arrow_L", "light_trails_L_button", nullptr},
     {"light_trails_arrow_R", "light_trails_R_button", nullptr},
     get_light_trails,
     set_light_trails},
    {"light_glow_option",
     "Light_glow",
     "on_option_08",
     "off_option_08",
     nullptr,
     0,
     0,
     1,
     {"lightglow_arrow_L", "light_glow_L_button", nullptr},
     {"lightglow_arrow_R", "light_glow_R_button", nullptr},
     get_light_glow,
     set_light_glow},
    {"anim_texture_option",
     "Animtexture",
     "on_option_10",
     "off_option_10",
     nullptr,
     0,
     0,
     1,
     {"anim_texture_arrow_L", "anim_texture_L_button", nullptr},
     {"anim_texture_arrow_R", "anim_texture_R_button", nullptr},
     get_texture_animation,
     set_texture_animation},
    {"part_system_option",
     "Partsystem",
     "on_option_11",
     "off_option_11",
     nullptr,
     0,
     0,
     1,
     {"partsystem_arrow_L", "partsystem_L_button", nullptr},
     {"partsystem_arrow_R", "partsystem_R_button", nullptr},
     get_particles,
     set_particles},
    {"motion_blur_option",
     "Motionblur",
     "on_option_12",
     "off_option_12",
     nullptr,
     0,
     0,
     1,
     {"motionblur_arrow_L", "motionblur_L_button", nullptr},
     {"motionblur_arrow_R", "motionblur_R_button", nullptr},
     get_motion_blur,
     set_motion_blur},
};

constexpr int kBindingCount = int(sizeof(kBindings) / sizeof(kBindings[0]));

}  // namespace

void OptionsScreens::show_graphics(PackagePlayer& player) {
    const GraphicsSettings& g = settings().graphics;
    for (int i = 1; i <= 3; ++i) show_named(player, "CardetailSlider_1_" + std::to_string(i), i <= detail_value(g));
    show_named(player, "CardetailSlider", kVisible);
    for (const char* n : {"Res_01", "Res_02", "Res_03", "Res_04", "Res_05"}) hide_named(player, n);
    const DisplaySettings& d = settings().display;
    int index = resolution_index(d);
    if (index < 0) index = 2;  // Automatic / unknown: use the 1024 x 768 slot for the text
    const int slot = index < 5 ? index : 4;
    const std::string name = "Res_0" + std::to_string(slot + 1);
    show_named(player, name, kVisible);
    set_named_text(player, name, resolution_text(d));
    if (graphics_row_ >= 0 && graphics_row_ < kGraphicsRowCount)
        player.set_focus(find_named(player, kGraphicsRows[graphics_row_]));
}

void OptionsScreens::setup_graphics(PackagePlayer& player) {
    graphics_row_ = std::clamp(graphics_row_, 0, kGraphicsRowCount - 1);
    // The package hides its parts in the Init chain and expects APPEAR from the screen code (as the controls page).
    for (size_t i = 0; i < player.object_count(); ++i) player.run_script(int(i), feng_hash("APPEAR"));
    for (const char* n : {"DefaultSetting", "Customize", "CardetailOption", "ResolutionOption"})
        show_named(player, n, kVisible);
    show_graphics(player);
}

std::optional<Screen> OptionsScreens::press_graphics(MenuKey key, PackagePlayer& player) {
    if (key == MenuKey::Back) {
        changes_.save = true;
        changes_.display = true;
        category_ = graphics_back_category_;
        row_ = graphics_back_row_;
        return graphics_back_;
    }
    if (key == MenuKey::Up || key == MenuKey::Down) {
        graphics_row_ = (graphics_row_ + (key == MenuKey::Up ? kGraphicsRowCount - 1 : 1)) % kGraphicsRowCount;
        show_graphics(player);
        return std::nullopt;
    }
    if (key == MenuKey::Accept) {
        if (graphics_row_ == kDefaultRow) {
            pending_renderer_.reset();
            pending_default_ = true;
            question_sent_ = false;
        } else if (graphics_row_ == kCustomizeRow) {
            changes_.save = true;
            customize_back_ = Screen::OptionsGraphics;
            customize_row_ = 0;
            return Screen::OptionsGraphicsCustomize;
        }
        return std::nullopt;
    }
    if (graphics_row_ == kDetailsRow && (key == MenuKey::Left || key == MenuKey::Right)) {
        const int step = key == MenuKey::Left ? -1 : 1;
        int value = detail_value(settings().graphics);
        if (value < 1 || value > 3)
            value = step > 0 ? 1 : 3;
        else
            value = ((value - 1 + step + 3) % 3) + 1;
        settings().graphics = graphics_preset(value - 1);
        changes_.save = true;
        show_graphics(player);
    } else if (graphics_row_ == kResolutionRow && (key == MenuKey::Left || key == MenuKey::Right)) {
        const int step = key == MenuKey::Left ? -1 : 1;
        int i = resolution_index(settings().display);
        if (i < 0) i = step > 0 ? kDisplaySizeCount - 1 : 0;
        i = ((i + step) % kDisplaySizeCount + kDisplaySizeCount) % kDisplaySizeCount;
        settings().display.width = kDisplaySizes[i][0];
        settings().display.height = kDisplaySizes[i][1];
        changes_.save = true;
        show_graphics(player);
    }
    return std::nullopt;
}

std::optional<MenuKey> OptionsScreens::point_graphics(const MenuMouse& mouse, PackagePlayer& player) {
    const auto select = [&](int row) {
        if (graphics_row_ == row) return;
        graphics_row_ = row;
        show_graphics(player);
    };
    if (mouse.over(player, "ResolutionOption") ||
        hit_any(mouse, player,
                {"resolution_L_button", "resolution_arrow_L", "resolution_R_button", "resolution_arrow_R"})) {
        select(kResolutionRow);
        if (!mouse.clicked()) return std::nullopt;
        if (hit_any(mouse, player, {"resolution_L_button", "resolution_arrow_L"})) return MenuKey::Left;
        return MenuKey::Right;
    }
    if (mouse.over(player, "CardetailOption") ||
        hit_any(mouse, player,
                {"cardetail_minus_button", "cardetail_minus", "cardetail_plus_button", "cardetail_plus"})) {
        select(kDetailsRow);
        if (!mouse.clicked()) return std::nullopt;
        if (hit_any(mouse, player, {"cardetail_minus_button", "cardetail_minus"})) return MenuKey::Left;
        return MenuKey::Right;
    }
    if (mouse.over(player, "Customize")) {
        select(kCustomizeRow);
        return mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
    }
    if (mouse.over(player, "DefaultSetting")) {
        select(kDefaultRow);
        return mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
    }
    return std::nullopt;
}

void OptionsScreens::show_customize(PackagePlayer& player) {
    const GraphicsSettings& g = settings().graphics;
    for (const char* n : {"Fog", "fog_option", "fog_L_button", "fog_R_button", "fog_arrow_L", "fog_arrow_R",
                          "on_option_09", "off_option_09"})
        hide_named(player, n);
    for (const RowBinding& b : kBindings) {
        show_named(player, b.row, kVisible);
        show_named(player, b.label, kVisible);
        const int value = b.get(g);
        if (b.blocks) {
            show_named(player, "sliders", kVisible);
            for (int i = 1; i <= b.blocks_count; ++i)
                show_named(player, std::string(b.blocks) + std::to_string(i), i <= value);
        }
        if (b.on_name) show_named(player, b.on_name, value != 0);
        if (b.off_name) show_named(player, b.off_name, value == 0);
    }
    player.set_focus(find_named(player, kBindings[customize_row_].row));
}

void OptionsScreens::setup_customize(PackagePlayer& player) {
    customize_row_ = std::clamp(customize_row_, 0, kBindingCount - 1);
    for (size_t i = 0; i < player.object_count(); ++i) player.run_script(int(i), feng_hash("APPEAR"));
    show_customize(player);
}

std::optional<Screen> OptionsScreens::press_customize(MenuKey key, PackagePlayer& player) {
    if (key == MenuKey::Back) {
        changes_.save = true;
        if (customize_back_ == Screen::OptionsList) {
            category_ = customize_back_category_;
            row_ = customize_back_row_;
            changes_.display = true;
        }
        return customize_back_;
    }
    if (key == MenuKey::Up || key == MenuKey::Down) {
        customize_row_ = (customize_row_ + (key == MenuKey::Up ? kBindingCount - 1 : 1)) % kBindingCount;
        show_customize(player);
        return std::nullopt;
    }
    const RowBinding& b = kBindings[customize_row_];
    if (key == MenuKey::Left || key == MenuKey::Right || key == MenuKey::Accept) {
        int value = b.get(settings().graphics);
        if (key == MenuKey::Accept) {
            if (b.max <= 1 && b.min == 0)
                value = value ? 0 : 1;
            else
                value = (value + 1 > b.max) ? b.min : value + 1;
        } else {
            const int step = key == MenuKey::Left ? -1 : 1;
            value = value + step;
            if (value < b.min) value = b.max;
            if (value > b.max) value = b.min;
        }
        b.set(settings().graphics, value);
        changes_.save = true;
        show_customize(player);
    }
    return std::nullopt;
}

std::optional<MenuKey> OptionsScreens::point_customize(const MenuMouse& mouse, PackagePlayer& player) {
    for (int i = 0; i < kBindingCount; ++i) {
        const RowBinding& b = kBindings[i];
        const bool left = hit_any(mouse, player, {b.minus[0], b.minus[1], b.minus[2]});
        const bool right = hit_any(mouse, player, {b.plus[0], b.plus[1], b.plus[2]});
        const bool over = mouse.over(player, b.row) || left || right;
        if (!over) continue;
        if (customize_row_ != i) {
            customize_row_ = i;
            show_customize(player);
        }
        if (!mouse.clicked()) return std::nullopt;
        if (left) return MenuKey::Left;
        if (right) return MenuKey::Right;
        if (b.blocks == nullptr) return MenuKey::Accept;
        return std::nullopt;
    }
    return std::nullopt;
}

}  // namespace nfsu::frontend
