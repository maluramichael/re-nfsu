// Graphics options: presets and ini keys (config/graphics_options) and the original PC_graphics / PC_customize_graphics
// screens in the options list.
#include <string>

#include "../app/graphics_wiring.h"
#include "check.h"
#include "config/graphics_options.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

struct Expected {
    int level;
    int car_reflection;
    bool world_env;
    int car_shadow;
    int headlights;
    bool car_geometry;
    bool crowds;
    int road_reflection;
    bool light_streaks;
    bool particles;
    bool motion_blur;
    int world_detail;
};

std::string focused(const PackagePlayer& p) {
    return p.focus() < 0 ? std::string() : p.package().objects[size_t(p.focus())].name;
}

std::string focused(const FrontEndFlow& flow) {
    return focused(flow.player());
}

bool shown(const FrontEndFlow& flow, const std::string& name) {
    const PackagePlayer& p = flow.player();
    const int o = p.package().find_object(feng_hash(name));
    return o >= 0 && p.state(size_t(o)).visible;
}

std::string text_of(const FrontEndFlow& flow, const std::string& name) {
    const PackagePlayer& p = flow.player();
    const int o = p.package().find_object(feng_hash(name));
    return o < 0 ? std::string() : to_utf8(p.state(size_t(o)).text);
}

void press(FrontEndFlow& flow, MenuKey key, int times = 1) {
    for (int i = 0; i < times; ++i) {
        flow.press(key);
        flow.update(100);
    }
}

}  // namespace

NFSU_TEST(graphics_presets) {
    // Table of GraphicsQuality_Set 0x410ed0.
    const Expected table[] = {
        {0, 0, false, 1, 0, false, false, 0, false, false, false, 1},
        {1, 1, false, 1, 0, true, false, 1, false, true, false, 1},
        {2, 2, true, 2, 1, true, true, 2, false, true, false, 3},
        {3, 3, true, 2, 1, true, true, 2, true, true, true, 3},
    };
    for (const Expected& e : table) {
        const GraphicsSettings g = graphics_preset(e.level);
        check(g.car_reflection == e.car_reflection && g.world_env_map == e.world_env && g.car_shadow == e.car_shadow &&
                  g.headlights == e.headlights && g.car_geometry == e.car_geometry && g.crowds == e.crowds &&
                  g.road_reflection == e.road_reflection && g.light_streaks == e.light_streaks &&
                  g.particles == e.particles && g.motion_blur == e.motion_blur && g.world_detail == e.world_detail &&
                  g.light_glow && g.texture_animation,
              "preset " + std::to_string(e.level));
        check(graphics_preset_level(g) == e.level, "level read back: " + std::to_string(e.level));
        check(parse_graphics_preset(graphics_preset_name(e.level)) == e.level, "preset name round trip");
    }
    GraphicsSettings custom = graphics_preset(3);
    custom.headlights = 0;
    check(graphics_preset_level(custom) == -1, "custom mix is not a preset");
    check(GraphicsSettings{} == graphics_preset(3), "default is level 3 (everything on)");
    check(parse_graphics_preset("unknown") == -1 && graphics_preset_name(-1) == nullptr, "unknown preset");
    check(parse_road_reflection("world+cars") == 2 && std::string(road_reflection_name(2)) == "world+cars",
          "road reflection names");
}

NFSU_TEST(graphics_settings_ini) {
    Settings s;
    check(graphics_key_value(s.graphics, "gfx_world_detail").value_or("") == "3" &&
              graphics_key_value(s.graphics, "gfx_headlights").value_or("") == "1" &&
              graphics_key_value(s.graphics, "gfx_car_shadow").value_or("") == "2",
          "default values in the ini");
    parse_settings(
        "gfx_car_reflection = 1\ngfx_world_env_map = 0\ngfx_car_shadow = 1\ngfx_headlights = 0\n"
        "gfx_car_geometry = 0\ngfx_crowds = 0\ngfx_road_reflection = off\ngfx_light_trails = 0\n"
        "gfx_light_glow = 0\ngfx_texture_animation = 0\ngfx_particles = 0\ngfx_motion_blur = 0\n"
        "gfx_world_detail = 2\n",
        s);
    check(s.graphics == GraphicsSettings{1, false, 1, 0, false, false, 0, false, false, false, false, false, 2},
          "all gfx keys read");
    Settings invalid;
    parse_settings(
        "gfx_car_reflection = 7\ngfx_car_shadow = 3\ngfx_world_detail = 4\n"
        "gfx_road_reflection = nope\ngfx_motion_blur = 7\n",
        invalid);
    check(invalid.graphics == GraphicsSettings{}, "invalid values change nothing");
    Settings shadow_off;
    parse_settings("gfx_car_shadow = 0\n", shadow_off);
    check(shadow_off.graphics.car_shadow == 0 && graphics_key_value(shadow_off.graphics, "gfx_car_shadow") == "0",
          "car shadow off is a valid setting");
    Settings back;
    parse_settings(format_settings(s), back);
    check(back.graphics == s.graphics, "round trip through format_settings/parse_settings");
}

NFSU_TEST(graphics_wiring_live_levels) {
    GraphicsSettings g;
    check(app::car_detail_lod(g) == 0, "Car Geometry Detail on starts at LOD A");
    g.car_geometry = false;
    check(app::car_detail_lod(g) == 1,
          "Car Geometry Detail off starts at LOD B (RenderFrame 0x40a580 / Render 0x56dc30)");
    g.car_shadow = 0;
    check(app::car_shadow_level(g) == 0, "Car Shadow off");
    g.car_shadow = 1;
    check(app::car_shadow_level(g) == 1, "Car Shadow blob");
    g.car_shadow = 2;
    check(app::car_shadow_level(g) == 2, "Car Shadow outline");
    g.car_shadow = 9;
    check(app::car_shadow_level(g) == 2, "Car Shadow is clamped");

    GraphicsSettings w;
    w.headlights = 0;
    w.road_reflection = 0;
    w.light_glow = false;
    w.texture_animation = false;
    w.world_detail = 1;
    w.crowds = false;
    const WorldRenderOptions wr = app::world_render_options(w);
    check(wr.headlights == 0 && wr.road_reflection == 0 && wr.light_glow == 0 && wr.texture_animation == 0 &&
              wr.world_detail == 1 && !wr.crowds,
          "world options follow every live switch");
    GraphicsSettings f;
    f.motion_blur = false;
    f.particles = false;
    f.light_glow = false;
    f.light_streaks = false;
    f.world_detail = 1;
    const fx::EffectsOptions ef = app::effects_options(f);
    check(!ef.motion_blur && !ef.particles && !ef.flares && !ef.light_streaks && ef.low_detail,
          "effect options follow every live switch");
}

namespace {

void default_settings_ask(FrontEndFlow& flow, const Settings& settings) {
    // Default Settings asks first and resets on OK, Cancel keeps the current values.
    press(flow, MenuKey::Up);  // Resolution wraps to Default Settings
    check(focused(flow) == "DefaultSetting", "Default Settings focused");
    press(flow, MenuKey::Accept);
    check(flow.dialog() != nullptr && focused(*flow.dialog()) == "button2", "Default Settings asks, Cancel chosen");
    const GraphicsSettings before_default = settings.graphics;
    press(flow, MenuKey::Accept);
    check(!flow.dialog() && settings.graphics == before_default, "Cancel keeps graphics settings");
    press(flow, MenuKey::Accept);
    press(flow, MenuKey::Left);
    press(flow, MenuKey::Accept);
    check(!flow.dialog() && settings.graphics == GraphicsSettings{} && shown(flow, "CardetailSlider_1_3"),
          "Default Settings reset");
}

void customize_car_rows(FrontEndFlow& flow, const Settings& settings) {
    using Screen = FrontEndFlow::Screen;
    // Customize Display Settings on PC_customize_graphics.fng.
    press(flow, MenuKey::Up);
    check(focused(flow) == "Customize", "Customize focused");
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OptionsGraphicsCustomize &&
              flow.player().package().name == "PC_customize_graphics.fng",
          "Customize opens PC_customize_graphics.fng");
    check(focused(flow) == "car_env_option", "first custom row: Car Reflection Update Rate");
    check(shown(flow, "CarenvmapSlider_1_1") && shown(flow, "CarenvmapSlider_1_3"), "three reflection blocks on");
    check(shown(flow, "on_option_12") && !shown(flow, "off_option_12"), "Motion Blur on");
    check(!shown(flow, "Fog") && !shown(flow, "fog_option"), "Fog is not offered (not in the PC game)");
    // Car Reflection Update Rate: 0..3 with blocks.
    press(flow, MenuKey::Left);
    check(settings.graphics.car_reflection == 2 && shown(flow, "CarenvmapSlider_1_2") &&
              !shown(flow, "CarenvmapSlider_1_3"),
          "one block less");
    // Car Headlight: row 3 (0 car_env, 1 world_env, 2 car_shadow, 3 headlight).
    press(flow, MenuKey::Down, 3);
    check(focused(flow) == "car_headlight_option", "Car Headlight focused");
    press(flow, MenuKey::Right);
    check(settings.graphics.headlights == 0 && shown(flow, "off_option_04") && !shown(flow, "on_option_04"),
          "Car Headlight off");
    press(flow, MenuKey::Right);
    check(settings.graphics.headlights == 1 && shown(flow, "on_option_04"), "Car Headlight on again");
    // Car Shadow (row 2): 0..2 with two blocks.
    press(flow, MenuKey::Up);
    check(focused(flow) == "car_shadow_option" && shown(flow, "car_shadow_Slider_1_1") &&
              shown(flow, "car_shadow_Slider_1_2"),
          "Car Shadow focused, two blocks at default");
    press(flow, MenuKey::Left);
    check(settings.graphics.car_shadow == 1 && shown(flow, "car_shadow_Slider_1_1") &&
              !shown(flow, "car_shadow_Slider_1_2"),
          "Car Shadow one block");
    press(flow, MenuKey::Left);
    check(settings.graphics.car_shadow == 0 && !shown(flow, "car_shadow_Slider_1_1") &&
              !shown(flow, "car_shadow_Slider_1_2"),
          "Car Shadow off");
    press(flow, MenuKey::Left);
    check(settings.graphics.car_shadow == 2 && shown(flow, "car_shadow_Slider_1_1") &&
              shown(flow, "car_shadow_Slider_1_2"),
          "Car Shadow wraps back to two blocks");
}

void customize_world_rows(FrontEndFlow& flow, const Settings& settings) {
    // Road Reflection Detail (row 7): two blocks.
    press(flow, MenuKey::Down, 5);
    check(focused(flow) == "reflect_frequency_option", "Road Reflection Detail focused");
    press(flow, MenuKey::Left);
    check(settings.graphics.road_reflection == 1 && shown(flow, "reflect_freq_Slider_1_1") &&
              !shown(flow, "reflect_freq_Slider_1_2"),
          "road reflection world only");
    // World Detail (row 6): three blocks.
    press(flow, MenuKey::Up);
    check(focused(flow) == "world_geometry_option", "World Detail focused");
    press(flow, MenuKey::Left);
    check(settings.graphics.world_detail == 2 && shown(flow, "WorldGeometrySlider_1_2") &&
              !shown(flow, "WorldGeometrySlider_1_3"),
          "World Detail medium");
    check(flow.take_option_changes().save, "custom change is saved");
}

}  // namespace

NFSU_TEST_DATA(graphics_screens_flow) {
    using Screen = FrontEndFlow::Screen;
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Settings settings;
    settings.display.width = 1024;
    settings.display.height = 768;
    flow.set_settings(&settings);
    flow.update(3000);

    press(flow, MenuKey::Down, 3);
    press(flow, MenuKey::Accept);
    press(flow, MenuKey::Down, 4);
    press(flow, MenuKey::Accept);
    press(flow, MenuKey::Down, 3);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OptionsGraphics && flow.player().package().name == "PC_graphics.fng",
          "Configure Graphics Card: PC_graphics.fng");
    check(focused(flow) == "ResolutionOption" && shown(flow, "ResolutionOption_text"), "top row is Resolution");
    check(
        shown(flow, "CardetailOption_text") && shown(flow, "CardetailSlider_1_1") && shown(flow, "CardetailSlider_1_3"),
        "Details has the three blocks of the original");
    check(shown(flow, "Res_03") && text_of(flow, "Res_03") == "1024 x 768", "1024 x 768 in Res_03");
    check(!shown(flow, "Res_01") && !shown(flow, "Res_05"), "other resolution texts are hidden");

    // Details: three positions, as Screen_PC_Graphics (value - 1 -> GraphicsQuality_Set).
    press(flow, MenuKey::Down);
    check(focused(flow) == "CardetailOption", "Details focused");
    press(flow, MenuKey::Left);
    check(settings.graphics == graphics_preset(1) && shown(flow, "CardetailSlider_1_2") &&
              !shown(flow, "CardetailSlider_1_3"),
          "left from high: medium (two blocks)");
    press(flow, MenuKey::Right);
    check(settings.graphics == graphics_preset(2) && shown(flow, "CardetailSlider_1_3"), "right: high again");
    check(flow.take_option_changes().save, "graphics change is saved");
    press(flow, MenuKey::Up);
    press(flow, MenuKey::Right);
    check(settings.display.width == 1280 && settings.display.height == 960 && text_of(flow, "Res_04") == "1280 x 960",
          "next resolution");
    check(flow.take_option_changes().save, "resolution is saved");

    default_settings_ask(flow, settings);
    customize_car_rows(flow, settings);
    customize_world_rows(flow, settings);
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::OptionsGraphics && focused(flow) == "Customize", "back on Customize");
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::OptionsList && focused(flow) == "OptionName_4", "back on Configure Graphics");
    check(flow.take_option_changes().display, "leaving the graphics screen applies the display");
}
