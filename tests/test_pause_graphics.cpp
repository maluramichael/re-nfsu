// Pause menu DISPLAY rows: graphics screen, INI persistence, Window Settings, live switches and Renderer*.
#include "platform/os.h"

#include <string>

#include "../app/display.h"
#include "assets/chunk.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/pause_menu.h"
#include "temp_folder.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

LanguageTable english(const std::string& game_dir) {
    return LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
}

std::string text_of(const PackagePlayer& p, const std::string& name) {
    const int o = p.package().find_object(feng_hash(name));
    return o < 0 ? std::string() : to_utf8(p.state(size_t(o)).text);
}

std::string focused(const PackagePlayer& p) {
    return p.focus() < 0 ? std::string() : p.package().objects[size_t(p.focus())].name;
}

void press(PauseMenu& menu, MenuKey key, int times = 1) {
    for (int i = 0; i < times; ++i) {
        menu.press(key);
        menu.update(100);
    }
}

// The row Renderer* of the Window Settings, focused.
void renderer_row(PauseMenu& menu, const Settings& settings) {
    const render::BuiltBackends built = render::built_backends();
    const render::Backend renderer_before = settings.display.renderer;
    const render::Backend active_renderer = render::effective_backend(renderer_before);
    check(text_of(menu.player(), "OptionNametext_5") == "Renderer*:" &&
              text_of(menu.player(), "OptionData_5") == render::backend_label(active_renderer),
          "Window Settings: Renderer* row");
    if (built.count <= 1) {
        press(menu, MenuKey::Right);
        check(!menu.dialog() && settings.display.renderer == renderer_before && !menu.take_changes().save,
              "single renderer row is disabled");
    } else {
        const render::Backend next = built.data[0] == active_renderer ? built.data[1] : built.data[0];
        press(menu, MenuKey::Right);
        check(menu.dialog() && focused(*menu.dialog()) == "button2" && settings.display.renderer == renderer_before &&
                  text_of(*menu.dialog(), "message_blurb").find("restart") != std::string::npos,
              "renderer change asks with the quit dialog");
        press(menu, MenuKey::Accept);
        check(!menu.dialog() && settings.display.renderer == renderer_before && !menu.take_changes().save,
              "Cancel keeps the renderer");
        press(menu, MenuKey::Right);
        press(menu, MenuKey::Left);
        press(menu, MenuKey::Accept);
        const OptionsChanges confirmed = menu.take_changes();
        check(!menu.dialog() && settings.display.renderer == next && confirmed.save && confirmed.display,
              "confirmed renderer change is saved");
    }
}

void customize_graphics(PauseMenu& menu, const Settings& settings) {
    press(menu, MenuKey::Accept);
    menu.take_effects();
    press(menu, MenuKey::Right);
    check(!settings.options.hud_gauges && menu.take_effects().hud, "Tacho aus");
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Accept);
    check(menu.player().package().name == "PC_customize_graphics.fng" && focused(menu.player()) == "car_env_option",
          "Customize: original PC_customize_graphics.fng");
    menu.take_changes();
    press(menu, MenuKey::Down, 3);
    press(menu, MenuKey::Right);
    check(!settings.graphics.headlights && menu.take_changes().save, "Car Headlight off");

    const nfsu::test::TempFolder folder("nfsu_pause_graphics");
    const std::string ini = folder.file("nfsu.ini");
    folder.write("nfsu.ini", "skip_intro = 0\n");
    constexpr bool kAutomated = false;
    app::Display display(settings.display, kAutomated, ini);
    display.save_graphics(settings.graphics);

    press(menu, MenuKey::Back);
    check(menu.player().package().name == "MU_PauseOptions_PC.fng" && focused(menu.player()) == "OptionName_2" &&
              menu.take_changes().display,
          "back on Customize");
    Settings reloaded;
    check(load_settings(ini, reloaded) && reloaded.graphics == settings.graphics && !reloaded.skip_intro,
          "graphics change survives leaving Customize and reloading nfsu.ini");
}

void window_settings(PauseMenu& menu, const Settings& settings) {
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Accept);
    check(text_of(menu.player(), "OptionTitle") == "GRAPHICS" &&
              text_of(menu.player(), "OptionNametext_1") == "Window Mode:",
          "Window Settings: engine window options");
    menu.take_changes();
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Right);
    const OptionsChanges integer_changes = menu.take_changes();
    check(!settings.display.integer_scale && integer_changes.live_display && !integer_changes.display &&
              integer_changes.save,
          "Integer Scaling off at once");
    press(menu, MenuKey::Down, 2);
    press(menu, MenuKey::Right);
    const OptionsChanges vsync_changes = menu.take_changes();
    check(!settings.display.vsync && vsync_changes.live_display && !vsync_changes.display, "VSync off at once");
    press(menu, MenuKey::Down);
    renderer_row(menu, settings);
    press(menu, MenuKey::Back);
    check(menu.take_changes().display && focused(menu.player()) == "OptionName_3", "back on Window Settings");
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Left);
    check(settings.options.track_map == TrackMapMode::TwoD && menu.take_effects().hud, "Karte 2-D");
    press(menu, MenuKey::Back);
}

}  // namespace

NFSU_TEST_DATA(pause_menu_graphics) {
    const LanguageTable language = english(game_dir);
    Settings settings;
    PauseMenu menu(PauseMenu::load_packages(game_dir), language, settings, {});
    menu.update(3000);
    press(menu, MenuKey::Down, 2);
    press(menu, MenuKey::Accept);
    check(menu.in_options() && menu.player().package().name == "MU_PauseOptionsSelector.fng", "options selector open");
    press(menu, MenuKey::Down, 4);
    check(focused(menu.player()) == "Display", "Display category focused");
    customize_graphics(menu, settings);
    window_settings(menu, settings);
}
