// OPTIONS: Belegungstabelle und ihre Schreibweise in nfsu.ini (config/bindings, config/game_options), Wirkung auf
// die Eingabe (game/player_input) und die Optionsbildschirme auf den Originalpaketen (frontend/options_screens).
#include "platform/os.h"

#include <cmath>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "game/player_input.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

std::string focused(const FrontEndFlow& flow) {
    const PackagePlayer& p = flow.player();
    return p.focus() < 0 ? std::string() : p.package().objects[size_t(p.focus())].name;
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

// Meldungsfenster prüfen und schließen.
void expect_dialog(FrontEndFlow& flow, uint32_t message, const std::string& what) {
    const PackagePlayer* d = flow.dialog();
    check(d != nullptr, what + ": Meldung offen");
    if (!d) return;
    const int o = d->package().find_object(feng_hash("message_blurb"));
    check(o >= 0 && d->state(size_t(o)).label_hash == message, what + ": richtiger Text");
    press(flow, MenuKey::Accept);
    check(flow.dialog() == nullptr, what + ": Enter schließt");
}

void expect_disabled(FrontEndFlow& flow, const std::string& name) {
    if (name == "GameTrailers" && flow.screen() == FrontEndFlow::Screen::OptionsList)
        press(flow, MenuKey::Back);  // this copy has a trailer
    else
        expect_dialog(flow, kFeatureDisabledText, name);
}

// The page waits for a key: the one of the internal menu is not taken, the page keeps waiting.
void expect_menu_key_refused(FrontEndFlow& flow, const Settings& settings) {
    const GameOptions before = settings.options;
    flow.take_option_changes();
    flow.capture_key(before.menu_key.keys[0]);
    check(before.menu_key.keys[0] != 0 && flow.capturing() && text_of(flow, "Throttle_map") == "...",
          "the menu key is refused, the page still waits");
    check(settings.options.bindings == before.bindings && settings.options.second_bindings == before.second_bindings &&
              settings.options.menu_key == before.menu_key && !flow.take_option_changes().save,
          "the menu key changes nothing");
}

// The internal menu sits on the default key of the throttle: the defaults do not give that key back to the car.
void defaults_spare_menu_key(FrontEndFlow& flow, Settings& settings, ControlBindings GameOptions::* table) {
    const GameOptions before = settings.options;
    ControlBindings expected = before.*table;
    const int key = expected[GameAction::Throttle].keys[0];
    expected[GameAction::Throttle].keys[0] = 0;
    set_binding_key(settings.options, "bind_menu", 0, key);
    press(flow, MenuKey::Customize);
    check(settings.options.*table == expected && text_of(flow, "Throttle_map") == "-",
          "defaults without the menu key " + key_name(key));
    check(settings.options.menu_key.keys[0] == key, "the menu keeps " + key_name(key));
    settings.options = before;
    press(flow, MenuKey::Customize);
    check(settings.options.*table == before.*table, "all defaults again with the menu on F10");
}

// CONTROLLER, third row: the same page with the bindings of player 2.
void second_player_controls(FrontEndFlow& flow, Settings& settings) {
    const ControlBindings first = settings.options.bindings;
    check(text_of(flow, "OptionNametext_3") == "Player 2 Controller Setup",
          "third row: " + text_of(flow, "OptionNametext_3"));
    press(flow, MenuKey::Down, 2);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OptionsControls && text_of(flow, "Throttle_map") == "W" &&
              text_of(flow, "Throttle_map_2") == "-" && text_of(flow, "Description").find("Player 2") == 0,
          "the keys of player 2");
    press(flow, MenuKey::Down, 2);
    press(flow, MenuKey::Accept);
    expect_menu_key_refused(flow, settings);
    flow.capture_key('I');
    check(text_of(flow, "Throttle_map") == "I" &&
              settings.options.second_bindings[GameAction::Throttle].keys[0] == 'I' &&
              settings.options.bindings == first && flow.take_option_changes().save,
          "I is the throttle of player 2, player 1 keeps their keys");
    press(flow, MenuKey::Customize);
    check(settings.options.second_bindings == default_second_bindings() && settings.options.bindings == first,
          "defaults of player 2 only");
    defaults_spare_menu_key(flow, settings, &GameOptions::second_bindings);
    press(flow, MenuKey::Back);
    press(flow, MenuKey::Up, 2);
    press(flow, MenuKey::Accept);
    check(text_of(flow, "Throttle_map") == "Up", "the first row is still player 1");
    press(flow, MenuKey::Back);
}

}  // namespace

NFSU_TEST(options_bindings_in_ini) {
    const ControlBindings& d = default_bindings();
    check(format_binding(d[GameAction::Throttle]) == "Up, Num 8, Joy Y-",
          "Vorgabe Gas: " + format_binding(d[GameAction::Throttle]));
    check(format_binding(d[GameAction::Handbrake]) == "Shift, None, Joy 2", "Handbremse hat eine Taste");
    for (size_t i = 0; i < kGameActionCount; ++i) {
        ActionBinding back;
        check(parse_binding(format_binding(d.action[i]), back) && back == d.action[i],
              "Rundlauf " + format_binding(d.action[i]));
    }
    for (int vk = 1; vk <= 0xfe; ++vk) {
        const std::string name = key_name(vk);
        check(name.find_first_of(",;#=") == std::string::npos && parse_key_name(name) == vk, "Tastenname " + name);
    }
    ActionBinding b;
    b.keys = {'X', 0};
    check(!parse_binding("Up, Nonsense", b) && b.keys[0] == 'X', "unbekannter Name ändert nichts");
    check(!parse_binding("Backspace", b) && !is_bindable_key(VK_BACK), "die Rücktaste ist nicht belegbar");
    check(parse_binding("", b) && b == ActionBinding{}, "leer: alles frei");
    check(parse_binding("None, W, POV Up", b) && b.keys[0] == 0 && b.keys[1] == 'W' &&
              b.joy == JoyInput{JoyInput::Kind::Pov, 0},
          "freier erster Platz bleibt frei");

    ControlBindings c = d;
    c.bind_key(GameAction::Throttle, 0, VK_DOWN);
    check(c[GameAction::Throttle].keys[0] == VK_DOWN && c[GameAction::Brake].keys[0] == 0 &&
              c[GameAction::Brake].keys[1] == VK_NUMPAD5,
          "eine Taste gehört immer nur einer Aktion");
    c.bind_joy(GameAction::Pause, {JoyInput::Kind::Button, 0});
    check(c[GameAction::Pause].joy.kind == JoyInput::Kind::Button && !c[GameAction::Nitrous].joy,
          "ein Joystick-Eingang auch");
}

NFSU_TEST(options_settings_round_trip) {
    Settings s;
    check(s.options.volume[0] == 9 && s.options.volume[5] == 9 && !s.options.manual_transmission &&
              s.options.track_map == TrackMapMode::ThreeD && s.options.jump_camera == 128,
          "Vorgaben");
    check(std::fabs(s.options.slider(VolumeKind::Music) - 0.9f) < 1e-5f &&
              std::fabs(s.options.slider(VolumeKind::Master) - 0.9f) < 1e-5f,
          "Reglerstellung 0..1");
    parse_settings(
        "volume_master = 5\nvolume_music = 0\ntransmission = manual\nspeed_units = mph\ntrack_map = off\n"
        "drive_camera = bumper\njump_camera = 0\nbind_throttle = W, None, Joy 8\n",
        s);
    check(s.options.volume[0] == 5 && s.options.volume[2] == 0 && s.options.manual_transmission &&
              s.options.speed_in_mph && s.options.track_map == TrackMapMode::Off && s.options.drive_camera == 2 &&
              s.options.jump_camera == 0 && s.options.bindings[GameAction::Throttle].keys[0] == 'W',
          "alle Schlüssel gelesen");
    parse_settings("volume_master = 11\ntransmission = clutch\nbind_throttle = Banana\n", s);
    check(s.options.volume[0] == 5 && s.options.manual_transmission &&
              s.options.bindings[GameAction::Throttle].keys[0] == 'W',
          "ungültige Werte ändern nichts");
    const std::string text = format_settings(s, "bind_throttle = Up\nmod_dir = mods\n");
    Settings back;
    parse_settings(text, back);
    check(back.options.bindings == s.options.bindings && back.options.volume == s.options.volume &&
              back.options.speed_in_mph && back.options.drive_camera == 2,
          "Rundlauf über den Dateitext");
    check(text.find("bind_throttle = Up\n") == std::string::npos && text.find("mod_dir = mods") != std::string::npos,
          "alte Zeile ersetzt, unbekannte behalten");
}

NFSU_TEST(options_bindings_drive_the_input) {
    ControlBindings b = default_bindings();
    b.bind_key(GameAction::Throttle, 0, 'W');
    b.bind_key(GameAction::Throttle, 1, 0);
    bool w = false, up = false;
    for (const KeyBinding& k : keyboard_bindings(b)) {
        w = w || (k.action == GameAction::Throttle && k.virtual_key == 'W');
        up = up || k.virtual_key == VK_UP;
    }
    check(w && !up, "Tastatur folgt der Tabelle: W gibt Gas, die Pfeiltaste nicht mehr");

    // Gas auf Knopf 8, Lenken auf der zweiten X-Achse.
    b.bind_joy(GameAction::Throttle, {JoyInput::Kind::Button, 7});
    b.bind_joy(GameAction::Left, {JoyInput::Kind::AxisMinus, 3});
    b.bind_joy(GameAction::Right, {JoyInput::Kind::AxisPlus, 3});
    JoystickState j;
    j.buttons = 1u << 7;
    j.rx = -1;
    j.y = -1;
    ActionState s;
    map_joystick(j, s, b);
    check(s.get(GameAction::Throttle) == 1 && s.has_steer_axis && std::fabs(s.steer_axis - 1) < 1e-6f,
          "Knopf gibt Gas, RX lenkt links");

    JoystickState rest, now;
    check(!detect_joy_input(rest, now), "nichts betätigt");
    now.z = 0.55f;
    check(!detect_joy_input(rest, now), "leicht bewegte Achse zählt nicht");
    now.z = -0.9f;
    check(detect_joy_input(rest, now) == JoyInput{JoyInput::Kind::AxisMinus, 2}, "Achse Z-");
    now.pov = 18000;
    check(detect_joy_input(rest, now) == JoyInput{JoyInput::Kind::Pov, 2}, "Steuerkreuz unten");
    now.buttons = 1u << 4;
    check(detect_joy_input(rest, now) == JoyInput{JoyInput::Kind::Button, 4}, "Knopf 5 geht vor");
    rest.z = 1;  // Pedal, das in Ruhe voll steht
    now = rest;
    check(!detect_joy_input(rest, now), "eine ruhende Achse am Anschlag zählt nicht");
}

static void car_rows(FrontEndFlow& flow, const Settings& settings) {
    // CAR: transmission and stability control.
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    press(flow, MenuKey::Right);
    check(settings.options.manual_transmission && text_of(flow, "OptionData_1") == "Manual", "Handschaltung");
    press(flow, MenuKey::Down);
    check(text_of(flow, "OptionData_2") == "On", "stability control is on by default");
    press(flow, MenuKey::Right);
    check(!settings.options.stability_control && text_of(flow, "OptionData_2") == "Off", "stability control off");
    press(flow, MenuKey::Back);
}

// The row Renderer* of the Window Settings, focused.
static void renderer_row(FrontEndFlow& flow, const Settings& settings) {
    const render::BuiltBackends built = render::built_backends();
    const render::Backend renderer_before = settings.display.renderer;
    const render::Backend active_renderer = render::effective_backend(renderer_before);
    check(text_of(flow, "OptionNametext_5") == "Renderer*:" &&
              text_of(flow, "OptionData_5") == render::backend_label(active_renderer),
          "Window Settings: Renderer* shows the concrete renderer");
    if (built.count <= 1) {
        check(text_of(flow, "OptionData_5") == render::backend_label(built.data[0]),
              "single built renderer is visible");
        press(flow, MenuKey::Right);
        check(flow.dialog() == nullptr && settings.display.renderer == renderer_before &&
                  !flow.take_option_changes().save,
              "single renderer row is disabled");
    } else {
        const render::Backend next = built.data[0] == active_renderer ? built.data[1] : built.data[0];
        press(flow, MenuKey::Right);
        check(flow.dialog() != nullptr && settings.display.renderer == renderer_before,
              "Renderer change asks before applying");
        if (flow.dialog()) {
            check(flow.dialog()->package().name == "GenericDialog.fng" &&
                      flow.dialog()->focus() == find_named(*flow.dialog(), "button2"),
                  "renderer question uses the quit dialog with Cancel chosen");
            const int m = flow.dialog()->package().find_object(feng_hash("message_blurb"));
            const std::string text = m < 0 ? std::string() : to_utf8(flow.dialog()->state(size_t(m)).text);
            check(text.find("restart") != std::string::npos &&
                      text.find(render::backend_label(next)) != std::string::npos,
                  "renderer question names the renderer and the restart");
        }
        press(flow, MenuKey::Accept);
        check(flow.dialog() == nullptr && settings.display.renderer == renderer_before,
              "Renderer question Cancel keeps the renderer");
        check(!flow.take_option_changes().save, "cancelled renderer change is not saved");
        press(flow, MenuKey::Right);
        press(flow, MenuKey::Left);
        press(flow, MenuKey::Accept);
        check(flow.dialog() == nullptr && settings.display.renderer == next,
              "Renderer question OK applies the renderer");
        const OptionsChanges renderer_changes = flow.take_option_changes();
        check(renderer_changes.save && renderer_changes.display, "renderer change is saved for the next start");
        check(format_settings(settings).find(std::string("renderer = ") + render::backend_name(next)) !=
                  std::string::npos,
              "renderer is written to nfsu.ini");
    }
}

// DISPLAY from Setup Player HUD on: Configure Graphics Card, then Window Settings down to its last row.
static void graphics_and_window_rows(FrontEndFlow& flow, const Settings& settings) {
    using Screen = FrontEndFlow::Screen;
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OptionsGraphics && flow.player().package().name == "PC_graphics.fng" &&
              focused(flow) == "ResolutionOption" && text_of(flow, "Res_03") == "1024 x 768",
          "Configure Graphics Card opens the original screen");
    flow.take_option_changes();
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Left);
    const OptionsChanges changed = flow.take_option_changes();
    check(settings.graphics == graphics_preset(1) && changed.save && !changed.display,
          "Details changes the preset, the window waits");
    press(flow, MenuKey::Back);
    check(flow.take_option_changes().display, "leaving the graphics screen applies the display");
    check(flow.screen() == Screen::OptionsList && focused(flow) == "OptionName_4", "back on Configure Graphics");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OptionsList && text_of(flow, "OptionNametext_1") == "Window Mode:" &&
              text_of(flow, "OptionData_2") == "On",
          "Window Settings: window mode, integer scaling, borders");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Right);
    const OptionsChanges integer_changes = flow.take_option_changes();
    check(!settings.display.integer_scale && integer_changes.live_display && !integer_changes.display &&
              integer_changes.save,
          "Integer Scaling off at once, window still waits");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Right);
    const OptionsChanges border_changes = flow.take_option_changes();
    check(
        !settings.display.blur_borders && border_changes.live_display && !border_changes.display && border_changes.save,
        "Borders change at once, window still waits");
    press(flow, MenuKey::Down);
    check(text_of(flow, "OptionNametext_4") == "VSync:" && text_of(flow, "OptionData_4") == "On",
          "Window Settings: VSync row");
    press(flow, MenuKey::Right);
    const OptionsChanges vsync_changes = flow.take_option_changes();
    check(!settings.display.vsync && vsync_changes.live_display && !vsync_changes.display && vsync_changes.save,
          "VSync off at once, not on leaving the page");
    press(flow, MenuKey::Down);
    renderer_row(flow, settings);
}

NFSU_TEST_DATA(options_screens_flow) {
    using Screen = FrontEndFlow::Screen;
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Settings settings;
    settings.display.width = 1024;
    settings.display.height = 768;
    flow.set_settings(&settings);
    flow.update(3000);

    // Hauptmenü: jeder Knopf hat ein Ziel oder eine Meldung.
    check(focused(flow) == "QuickRace", "Start auf QUICK RACE");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::UgStats, "STATISTICS öffnet die Statistik");
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::MainMenu && focused(flow) == "QuickRace", "zurück ins Hauptmenü");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    expect_dialog(flow, kFeatureDisabledText, "CUSTOMIZE RIDE");
    press(flow, MenuKey::Down, 2);
    check(focused(flow) == "Online", "unten PLAY ONLINE");
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OnlineMenu, "PLAY ONLINE opens its own menu");
    press(flow, MenuKey::Back);
    check(focused(flow) == "Online", "and Back leads to where it came from");
    press(flow, MenuKey::Up);
    check(focused(flow) == "Options", "darüber OPTIONS");
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::Options && focused(flow) == "Audio", "OPTIONS: Rubrikenwahl auf AUDIO");

    // SAVE/LOAD without a profile and TRAILERS without a trailer say so (with: test_load_save.cpp), CREDITS zeigt den
    // Abspann (EA GAMES TRAX: options_trax_screen).
    press(flow, MenuKey::Down, 6);
    for (const char* name : {"SavingOptions", "Credits", "GameTrailers"}) {
        check(focused(flow) == name, std::string("Fokus ") + name);
        press(flow, MenuKey::Accept);
        if (std::string(name) == "Credits") {
            check(flow.screen() == Screen::Credits && flow.credits().line_count() > 100, "Abspann offen");
            press(flow, MenuKey::Back);
            check(flow.screen() == Screen::Options && focused(flow) == name, "zurück auf CREDITS");
        } else {
            expect_disabled(flow, name);
        }
        press(flow, MenuKey::Down);
    }
    check(focused(flow) == "Audio", "umlaufend zurück auf AUDIO");

    // AUDIO: sechs Regler.
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OptionsList && focused(flow) == "OptionName_1", "AUDIO offen");
    check(shown(flow, "VolSlider_6_9") && !shown(flow, "VolSlider_6_10") && !shown(flow, "OptionName_7"),
          "sechs Zeilen, neun von zehn Balken");
    press(flow, MenuKey::Down, 2);
    press(flow, MenuKey::Left, 3);
    check(settings.options.volume[size_t(VolumeKind::Music)] == 6 && shown(flow, "VolSlider_3_6") &&
              !shown(flow, "VolSlider_3_7"),
          "Musik auf 6");
    check(flow.take_option_changes().audio, "Ton sofort übernehmen");
    press(flow, MenuKey::Right, 9);
    check(settings.options.volume[size_t(VolumeKind::Music)] == 10, "oben Schluss");
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::Options && flow.take_option_changes().save, "Zurück speichert");

    // CAMERA
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(text_of(flow, "OptionData_1") == "Far", "Kamera: " + text_of(flow, "OptionData_1"));
    press(flow, MenuKey::Left);
    check(settings.options.drive_camera == 2, "links von Far: Bumper Cam");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Right, 3);
    check(settings.options.jump_camera == kJumpCameraMax, "Sprungkamera ganz auf");
    press(flow, MenuKey::Left, 6);
    check(settings.options.jump_camera == 0, "und aus");
    press(flow, MenuKey::Back);

    car_rows(flow, settings);

    // CONTROLLER: Tastenbelegung.
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OptionsControls && flow.player().package().name == "PC_keyboard_config.fng",
          "Tastenbelegung offen");
    check(text_of(flow, "Throttle_map") == "Up" && text_of(flow, "Throttle_map_2") == "Num 8", "Gas: Up, Num 8");
    press(flow, MenuKey::Down, 2);
    press(flow, MenuKey::Accept);
    check(flow.capturing() && text_of(flow, "Throttle_map") == "...", "wartet auf eine Taste");
    flow.capture_key(VK_BACK);
    check(flow.capturing(), "Rücktaste lässt sich nicht belegen");
    expect_menu_key_refused(flow, settings);
    flow.capture_key('W');
    check(!flow.capturing() && settings.options.bindings[GameAction::Throttle].keys[0] == 'W' &&
              text_of(flow, "Throttle_map") == "W" && flow.take_option_changes().save,
          "W liegt auf Gas");
    press(flow, MenuKey::Accept);
    flow.capture_key(VK_ESCAPE);
    check(!flow.capturing() && settings.options.bindings[GameAction::Throttle].keys[0] == 'W', "Escape bricht ab");
    press(flow, MenuKey::Accept);
    check(flow.request_window_close() && flow.asking() && !flow.capturing(),
          "closing the window ends the wait and asks");
    press(flow, MenuKey::Back);
    press(flow, MenuKey::Customize);
    check(settings.options.bindings == default_bindings(), "C stellt die Vorgaben her");
    defaults_spare_menu_key(flow, settings, &GameOptions::bindings);
    // Reiter Joypad.
    press(flow, MenuKey::Up, 3);
    press(flow, MenuKey::Right);
    check(flow.player().package().name == "PC_joypad_config.fng" && text_of(flow, "Throttle_map") == "Joy Y-",
          "Joypad: Gas auf Joy Y-");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    flow.capture_joy({JoyInput::Kind::Button, 9});
    check(settings.options.bindings[GameAction::Left].joy == JoyInput{JoyInput::Kind::Button, 9},
          "Knopf 10 lenkt links");
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::OptionsList && flow.take_option_changes().save, "zurück zu CONTROLLER");
    second_player_controls(flow, settings);
    press(flow, MenuKey::Back);

    // DISPLAY und Grafik.
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    press(flow, MenuKey::Left);
    check(settings.options.track_map == TrackMapMode::TwoD, "links von 3-D: 2-D");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Right);
    check(settings.options.speed_in_mph && text_of(flow, "OptionData_2") == "MPH", "mph");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OptionsHud, "Setup Player HUD");  // tests/test_hud_setup.cpp
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::OptionsList && focused(flow) == "OptionName_3", "back on Setup Player HUD");
    graphics_and_window_rows(flow, settings);
    press(flow, MenuKey::Back);
    check(flow.take_option_changes().display && flow.screen() == Screen::OptionsList && focused(flow) == "OptionName_5",
          "back on Window Settings");
    press(flow, MenuKey::Back);
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::MainMenu && focused(flow) == "Options", "back in the main menu on OPTIONS");
}

namespace {

// OPTIONS, EA GAMES TRAX, just opened.
void open_trax(FrontEndFlow& flow, Settings& settings, const std::vector<std::string>& own_files = {}) {
    flow.set_settings(&settings);
    std::vector<SongText> texts;
    const size_t count = own_files.empty() ? size_t(kSongCount) : own_files.size();
    texts.reserve(count);
    for (size_t k = 0; k < count; ++k)
        texts.push_back({widen("title " + std::to_string(k)), widen("artist " + std::to_string(k)),
                         widen("album " + std::to_string(k)), own_files.empty() ? std::string() : own_files[k]});
    flow.set_songs(std::move(texts));
    flow.update(3000);
    press(flow, MenuKey::Down, 3);
    press(flow, MenuKey::Accept);
    press(flow, MenuKey::Down, 5);
    flow.take_option_changes();
    press(flow, MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::OptionsTrax, "screen open");
}

}  // namespace

// EA GAMES TRAX on the original package: four rows over 26 songs, switch and play mode, what is reported.
NFSU_TEST_DATA(options_trax_screen) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Settings settings;
    open_trax(flow, settings);
    check(flow.take_option_changes().preview == 0, "the first song is played");
    check(text_of(flow, "TrackNumber_DATA_01") == "01" && text_of(flow, "TrackTitle_DATA_01") == "title 0" &&
              text_of(flow, "ArtistName_DATA_04") == "artist 3" && text_of(flow, "AlbumTitle_DATA_01") == "album 0",
          "rows show songs 1 to 4");
    const std::string race = text_of(flow, "ToggleOnOff_01");

    // Left and right run through Off, Menu, Race, All.
    SongList& songs = settings.options.songs;
    press(flow, MenuKey::Right);
    check(songs.entries[0].mode == SongMode::All && text_of(flow, "ToggleOnOff_01") != race, "right of Race: All");
    press(flow, MenuKey::Right);
    check(songs.entries[0].mode == SongMode::Off, "right of All: Off");
    press(flow, MenuKey::Left, 2);
    check(songs.entries[0].mode == SongMode::Race && text_of(flow, "ToggleOnOff_01") == race, "left twice: Race");
    const OptionsChanges changes = flow.take_option_changes();
    check(changes.save && changes.songs && !changes.preview, "a switch is saved and does not restart the song");

    press(flow, MenuKey::Accept);
    check(songs.random, "play mode RANDOM");
    press(flow, MenuKey::Accept);
    check(!songs.random, "play mode SEQUENTIAL");
}

// The same screen: scrolling, moving a song and the way back.
NFSU_TEST_DATA(options_trax_order) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Settings settings;
    open_trax(flow, settings);
    const SongList& songs = settings.options.songs;

    // The window of four rows follows the selection and stops at both ends.
    press(flow, MenuKey::Up);
    check(flow.options().trax().selected() == 0, "stops at the first song");
    press(flow, MenuKey::Down, 5);
    check(flow.take_option_changes().preview == 5 && text_of(flow, "TrackNumber_DATA_04") == "06" &&
              text_of(flow, "TrackNumber_DATA_01") == "03",
          "sixth song in the last row");
    press(flow, MenuKey::Down, 40);
    check(flow.options().trax().selected() == 25 && text_of(flow, "TrackTitle_DATA_04") == "title 25",
          "stops at the last song");

    // Grab, move by one, and the song is put down.
    press(flow, MenuKey::Customize);
    check(flow.options().trax().grabbed(), "song grabbed");
    press(flow, MenuKey::Up);
    check(songs.entries[24].song == 25 && songs.entries[25].song == 24 && flow.options().trax().selected() == 24 &&
              !flow.options().trax().grabbed(),
          "the grabbed song went up one place");
    press(flow, MenuKey::Up);
    check(songs.entries[24].song == 25 && flow.options().trax().selected() == 23, "the next arrow only selects");
    flow.take_option_changes();
    press(flow, MenuKey::Back);
    const OptionsChanges changes = flow.take_option_changes();
    check(flow.screen() == FrontEndFlow::Screen::Options && focused(flow) == "EATrax" && changes.save &&
              changes.preview_end,
          "back to OPTIONS, saved, music goes on");
}

// The songs of a music folder on the same screen: any number of them, switches kept by file name.
NFSU_TEST_DATA(options_trax_own_songs) {
    for (const int count : {1, 3, 40}) {
        FrontEndFlow flow = FrontEndFlow::load(game_dir);
        Settings settings;
        settings.options.own_songs["file 0.mp3"] = SongMode::Off;
        std::vector<std::string> files;
        files.reserve(size_t(count));
        for (int k = 0; k < count; ++k) files.push_back("file " + std::to_string(k) + ".mp3");
        open_trax(flow, settings, files);
        const std::string name = std::to_string(count) + " songs: ";
        const std::string off = text_of(flow, "ToggleOnOff_01");
        press(flow, MenuKey::Left);
        check(settings.options.own_songs.empty() && text_of(flow, "ToggleOnOff_01") != off, name + "left of Off: All");
        press(flow, MenuKey::Down, 50);
        check(flow.options().trax().selected() == count - 1, name + "stops at the last song");
        press(flow, MenuKey::Right, 2);
        const std::string last = files.back();
        check(settings.options.own_songs == OwnSongModes{{last, SongMode::Menu}}, name + "Menu for the last file");
        check(flow.take_option_changes().save, name + "saved");
        const int fourth = flow.player().package().find_object(feng_hash("trax_backing_04"));
        check(flow.player().state(size_t(fourth)).visible == (count >= 4), name + "rows without a song are hidden");

        press(flow, MenuKey::Accept);
        press(flow, MenuKey::Customize);
        check(!flow.options().trax().grabbed() && !flow.take_option_changes().songs &&
                  settings.options.songs == SongList(),
              name + "no order and no play mode, the choice for the songs of the game stays");
    }
}

// Mit Karrieredaten (wie im Spiel) führt CUSTOMIZE RIDE in die Garage, OPTIONS bleibt daneben erreichbar.
NFSU_TEST_DATA(options_and_garage_from_main_menu) {
    using Screen = FrontEndFlow::Screen;
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    Career career(load_career_events(frontb), load_upgrade_prices(frontb));
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.update(3000);
    press(flow, MenuKey::Down, 2);
    check(focused(flow) == "Customize", "Fokus auf CUSTOMIZE RIDE");
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::RideSelect && !flow.dialog(), "CUSTOMIZE RIDE: Autowahl der Garage");
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::Garage, "Enter: Garage mit " + flow.car());
    press(flow, MenuKey::Back);
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::MainMenu, "zurück ins Hauptmenü");
    press(flow, MenuKey::Down, 3);
    check(focused(flow) == "Options", "Fokus auf OPTIONS");
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::Options, "OPTIONS öffnet");
}

NFSU_TEST_DATA(options_notice) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.update(3000);
    flow.show_notice(u"The selected renderer could not be started.");
    const PackagePlayer* d = flow.dialog();
    check(d != nullptr && d->package().name == "GenericOKDialog.fng", "notice uses GenericOKDialog.fng");
    if (d) {
        const int m = d->package().find_object(feng_hash("message_blurb"));
        check(m >= 0 && to_utf8(d->state(size_t(m)).text).find("renderer") != std::string::npos,
              "notice shows its text");
        check(d->focus() == find_named(*d, "button1"), "notice focuses OK");
    }
    press(flow, MenuKey::Accept);
    check(flow.dialog() == nullptr, "notice closes with Accept");
}
