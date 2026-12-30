// Internes Menü (docs/module-menu.md): Zeilen, Werte aus und in Settings, Navigation, Tastenbelegung. Ohne Fenster.
#include "platform/os.h"

#include <algorithm>
#include <string>

#include "check.h"
#include "config/bindings.h"
#include "config/menu_entries.h"
#include "config/settings.h"

using namespace nfsu;
using nfsu::test::check;
using re::menu::Menu;
using re::menu::Nav;

namespace {

bool has_entry(const char* key) {
    const std::vector<re::menu::Entry>& entries = internal_menu_entries();
    return std::any_of(entries.begin(), entries.end(),
                       [&](const re::menu::Entry& e) { return std::string(e.id) == key; });
}

Menu make_menu(Settings& s) {
    Menu menu(internal_menu_entries(), internal_menu_hooks());
    menu.load(settings_store(s));
    return menu;
}

void go_to_row(Menu& menu, const char* tab, const char* id) {
    menu.open();
    for (int i = 0; i < 12 && menu.tabs()[size_t(menu.tab())] != tab; ++i) menu.nav(Nav::NextTab);
    for (int i = 0; i < 40 && std::string(menu.rows()[size_t(menu.row())]->id) != id; ++i) menu.nav(Nav::Down);
}

}  // namespace

NFSU_TEST(internal_menu_covers_option_fields) {
    for (const OptionField& f : option_fields()) check(has_entry(f.key), std::string("Menüzeile für ") + f.key);
    for (const char* key : {"integer", "borders", "window", "fullscreen", "vsync", "skip_intro", "traffic",
                            "street_props", "start_scene"})
        check(has_entry(key), std::string("Menüzeile für ") + key);
    const Menu menu(internal_menu_entries(), internal_menu_hooks());
    check(menu.tabs() ==
              std::vector<std::string>({"Interface", "Graphics", "Sound", "Game", "Controls", "Player 2", "Saves"}),
          "seven tabs in this order");
    check(internal_menu_label("volume_music") == "Music volume" && internal_menu_label("Sound") == "Sound",
          "Beschriftung englisch wie der Launcher, Reiter für sich");
}

NFSU_TEST(internal_menu_reads_and_writes_settings) {
    Settings s;
    s.display.integer_scale = false;
    s.display.vsync = false;
    s.display.mode = WindowMode::Borderless;
    s.display.fullscreen = WindowMode::Borderless;
    s.skip_intro = false;
    s.traffic = false;
    s.options.volume[2] = 4;
    s.options.hud_lap_info = false;
    s.options.track_map = TrackMapMode::Off;
    s.options.jump_camera = 64;
    s.options.bindings.bind_key(GameAction::Throttle, 0, 'W');
    Menu menu = make_menu(s);
    check(menu.value("integer") == 0 && menu.value("vsync") == 0 && menu.value("skip_intro") == 0 &&
              menu.value("traffic") == 1,
          "Schalter und Auswahl aus Settings");
    check(menu.value("window") == 1 && menu.value("volume_music") == 4 && menu.value("hud_lap_info") == 0 &&
              menu.value("hud_gauges") == 1,
          "Fenstermodus, Regler und HUD-Schalter aus Settings");
    check(menu.value("track_map") == 2 && menu.value("jump_camera") == 1, "Auswahl nach Index (Off = 2, 64 = 1)");
    check(menu.value("bind_throttle") == 'W' && menu.value("bind_menu") == 0x79, "Taste: W, Menütaste F10");

    menu.set("integer", 1);
    menu.set("vsync", 1);
    menu.set("window", 2);
    menu.set("volume_music", 10);
    menu.set("hud_lap_info", 1);
    menu.set("traffic", 0);
    menu.set("track_map", 1);
    menu.set("transmission", 1);
    menu.save(settings_store(s));
    check(s.display.integer_scale && s.display.vsync && s.display.mode == WindowMode::Exclusive &&
              s.options.volume[2] == 10 && s.options.hud_lap_info && s.traffic &&
              s.options.track_map == TrackMapMode::TwoD && s.options.manual_transmission,
          "geänderte Werte stehen in Settings");
    check(s.options.bindings[GameAction::Throttle].keys[0] == 'W', "unveränderte Belegung bleibt");

    Settings again;
    parse_settings(format_settings(s), again);
    check(again.options.volume[2] == 10 && again.display.mode == WindowMode::Exclusive && again.traffic,
          "die ini trägt die Werte (format_settings und parse_settings)");
}

NFSU_TEST(internal_menu_navigation_and_keys) {
    Settings s;
    Menu menu = make_menu(s);
    check(!menu.is_open(), "geschlossen am Anfang");
    menu.nav(Nav::Down);
    check(menu.row() == 0, "geschlossen: Tasten wirken nicht");
    menu.set_allowed(false);
    menu.open();
    check(!menu.is_open(), "im Hintergrundmodus und im Autopiloten öffnet es nie");
    menu.set_allowed(true);

    go_to_row(menu, "Sound", "volume_master");
    const int before = menu.value("volume_master");
    menu.nav(Nav::Left);
    check(menu.value("volume_master") == before - 1, "links verkleinert den Regler");
    for (int i = 0; i < 20; ++i) menu.nav(Nav::Right);
    check(menu.value("volume_master") == 10, "Regler bleibt bei 10");

    go_to_row(menu, "Controls", "bind_menu");
    menu.nav(Nav::Activate);
    check(menu.capturing(), "Aktivieren auf einer Tastenzeile fängt die nächste Taste");
    menu.capture(VK_F9);
    check(!menu.capturing() && menu.value("bind_menu") == VK_F9, "F9 ist die neue Menütaste");
    menu.save(settings_store(s));
    check(s.options.menu_key.keys[0] == VK_F9, "Menütaste steht in Settings");
    Settings again;
    parse_settings(format_settings(s), again);
    check(again.options.menu_key.keys[0] == VK_F9, "und in der ini (bind_menu)");

    go_to_row(menu, "Controls", "bind_camera");
    menu.nav(Nav::Activate);
    menu.capture(VK_F9);
    menu.save(settings_store(s));
    menu.load(settings_store(s));
    check(s.options.menu_key.keys[0] == VK_F9 && s.options.bindings[GameAction::Camera].keys[0] != VK_F9 &&
              menu.value("bind_camera") != VK_F9,
          "eine Aktion kann nicht auf die Menütaste (nach dem Laden zeigt das Menü den wahren Wert)");
    const int camera_key = s.options.bindings[GameAction::Camera].keys[0];
    go_to_row(menu, "Controls", "bind_menu");
    menu.nav(Nav::Activate);
    menu.capture(camera_key);
    menu.save(settings_store(s));
    check(camera_key != 0 && s.options.menu_key.keys[0] == camera_key &&
              s.options.bindings[GameAction::Camera].keys[0] == 0,
          "die Menütaste nimmt die Taste der Aktion weg");

    go_to_row(menu, "Controls", "bind_menu");
    menu.nav(Nav::Activate);
    menu.capture('W');
    menu.save(settings_store(s));
    check(s.options.second_bindings[GameAction::Throttle].keys[0] == 0, "and the key of player 2 as well");

    menu.nav(Nav::Back);
    check(!menu.is_open(), "Zurück schließt");
    const std::vector<std::string> tabs = menu.tabs();
    check(std::find(tabs.begin(), tabs.end(), "Developer") == tabs.end(), "kein Entwicklerreiter ohne Freischaltung");
}
