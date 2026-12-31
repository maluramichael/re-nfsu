// Pausemenü mit OPTIONS im Rennen (frontend/pause_menu) und die Seiten nach dem Ziel (frontend/race_results) ohne
// Grafik auf den Originalpaketen, dazu die Menütasten (frontend/menu_input) und die Anzeigeoptionen (hud_model).
#include "platform/os.h"

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "autopilot/autopilot.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/language.h"
#include "fpu24.h"
#include "frontend/feng_hash.h"
#include "frontend/menu_input.h"
#include "frontend/pause_menu.h"
#include "frontend/race_results.h"
#include "hud/hud.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

LanguageTable english(const std::string& game_dir) {
    return LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
}

int object(const PackagePlayer& p, const std::string& name) {
    return p.package().find_object(feng_hash(name));
}

bool shown(const PackagePlayer& p, const std::string& name) {
    const int o = object(p, name);
    return o >= 0 && p.state(size_t(o)).visible;
}

std::string text_of(const PackagePlayer& p, const std::string& name) {
    const int o = object(p, name);
    return o < 0 ? std::string() : to_utf8(p.state(size_t(o)).text);
}

std::string focused(const PackagePlayer& p) {
    return p.focus() < 0 ? std::string() : p.package().objects[size_t(p.focus())].name;
}

float knob_x(const PackagePlayer& p, const std::string& name) {
    const int o = object(p, name);
    return o < 0 ? 0.0f : p.world(o).origin_x;
}

void press(PauseMenu& menu, MenuKey key, int times = 1) {
    for (int i = 0; i < times; ++i) {
        menu.press(key);
        menu.update(100);
    }
}

// The chosen row and OK in its question.
void confirm(PauseMenu& menu) {
    press(menu, MenuKey::Accept);
    press(menu, MenuKey::Left);
    press(menu, MenuKey::Accept);
}

void escape(PauseMenu& menu) {
    menu.escape();
    menu.update(100);
}

struct FakeKeyboard {
    std::set<int> down;
    std::string typed;
    bool key_down(int k) const { return down.count(k) != 0; }
    HWND handle() const { return nullptr; }
    std::string take_chars() {
        std::string out;
        out.swap(typed);
        return out;
    }
};

struct FakeTarget {
    struct Tabs {
        bool joypad_tab() const { return false; }
    };
    bool waiting = false;
    std::vector<MenuKey> pressed;
    std::vector<int> captured;
    bool capturing() const { return waiting; }
    Tabs options() const { return {}; }
    void press(MenuKey k) {
        pressed.push_back(k);
        if (waiting && k == MenuKey::Back) waiting = false;
    }
    void capture_key(int k) {
        captured.push_back(k);
        waiting = false;
    }
    void capture_joy(const JoyInput&) {}
    // Wie FrontEndFlow auf der Profilseite.
    bool entering = false;
    std::string name;
    bool typing() const { return entering; }
    void type_char(char c) { name += c; }
};

// Pakete aus INGAMEB.BUN wie hud::Hud::show_screen, ohne Gerät.
struct Screens {
    std::vector<FengPackage> packages;
    std::unique_ptr<PackagePlayer> player;

    explicit Screens(const std::string& game_dir) : packages(hud::load_ingame_packages(game_dir)) {}
    ResultsFlow::ShowScreen show() {
        return [this](const std::string& name) {
            const FengPackage* p = find_package(packages, name);
            player = p ? std::make_unique<PackagePlayer>(*p) : nullptr;
            return player.get();
        };
    }
};

CareerRun tournament() {
    CareerEvent e;
    e.id = 6;
    e.kind = 1;
    e.mode = 0;
    for (int s = 0; s < 2; ++s) e.stages.push_back({int16_t(1003 + s), 2, 0});
    return CareerRun(e, 1, {{0, "Player", "MIATA"}, {100, "a", "CIVIC"}, {101, "b", "GOLF"}, {102, "c", "NEON"}});
}

std::vector<StageRow> player_first() {
    return {{0, 1, true, 90.0}, {100, 2, true, 91.0}, {101, 3, true, 92.0}, {102, 4, true, 93.0}};
}

ResultsKeys accept() {
    ResultsKeys k;
    k.accept = true;
    return k;
}

}  // namespace

NFSU_TEST(pause_menu_keys) {
    FakeKeyboard keys;
    FakeTarget target;
    MenuInput input;
    keys.down = {VK_ESCAPE, VK_RETURN};  // die Tasten, die die Pause geöffnet haben
    input.sync(keys);
    check(!input.poll(keys, target) && !input.escaped() && target.pressed.empty(), "gehaltene Tasten zählen nicht");
    keys.down.clear();
    input.poll(keys, target);
    keys.down = {VK_DOWN};
    check(input.poll(keys, target) && target.pressed == std::vector<MenuKey>{MenuKey::Down}, "Pfeil unten");
    check(!input.poll(keys, target) && target.pressed.size() == 1, "gehalten: nur einmal");
    keys.down = {VK_ESCAPE};
    check(input.poll(keys, target) && input.escaped(), "Escape");
    check(!input.poll(keys, target) && !input.escaped(), "Escape gehalten: nur einmal");

    // Belegung wartet: die Eingabetaste, die sie gestartet hat, zählt nicht, die nächste geht an die Belegung.
    keys.down = {VK_RETURN};
    target.waiting = true;
    target.pressed.clear();
    check(input.poll(keys, target) && target.captured.empty(), "Enter vom Start zählt nicht");
    keys.down = {VK_RETURN, 'P'};
    check(input.poll(keys, target) && target.captured == std::vector<int>{'P'}, "P wird aufgenommen");
    check(!input.poll(keys, target) && target.pressed.empty(), "P steuert nicht auch noch das Menü");
    keys.down.clear();
    input.poll(keys, target);
    target.waiting = true;
    input.poll(keys, target);
    keys.down = {VK_ESCAPE};
    input.poll(keys, target);
    check(target.captured.back() == VK_ESCAPE && !input.escaped(), "Escape bricht nur die Aufnahme ab");
    check(!input.poll(keys, target) && !input.escaped(), "und wirkt danach nicht noch einmal");

    keys.down = {'Q'};
    target.pressed.clear();
    check(!input.poll(keys, target) && target.pressed == std::vector<MenuKey>{MenuKey::Quit},
          "Q geht ins Menü, bleibt aber für die belegte Pausetaste frei");

    // Hauptmenü: beim Tippen zählen die Zeichen, als Tasten nur links und rechts.
    keys.down.clear();
    keys.typed = "x";
    target.pressed.clear();
    poll_front_end(input, keys, target);
    check(target.name.empty() && target.pressed.empty(), "ohne Namenseingabe werden Zeichen verworfen");
    target.entering = true;
    keys.down = {'D', VK_LEFT, VK_ESCAPE};
    keys.typed = "Dq";
    poll_front_end(input, keys, target);
    check(target.name == "Dq" && target.pressed == std::vector<MenuKey>{MenuKey::Left},
          "D tippt, statt zu löschen; links bewegt die Schreibmarke");
    target.entering = false;
    keys.down.clear();
    poll_front_end(input, keys, target);
    target.pressed.clear();
    keys.down = {VK_ESCAPE};
    poll_front_end(input, keys, target);
    check(target.pressed == std::vector<MenuKey>{MenuKey::Back}, "Escape wie Zurück");

    MenuKey k = MenuKey::Up;
    check(parse_menu_key("enter", k) && k == MenuKey::Accept && !parse_menu_key("pause", k), "Namen aus -keys");
    check(parse_menu_key("delete", k) && k == MenuKey::Delete && parse_menu_key("quit", k) && k == MenuKey::Quit,
          "Tasten der Profilseite");
}

static void aid_effects(const GameOptions& before) {
    GameOptions o = before;
    o.shift_assist = false;
    check(changed_options(before, o).transmission && !changed_options(before, o).stability_control, "shift assist");
    o = before;
    o.stability_control = false;
    check(changed_options(before, o).stability_control && !changed_options(before, o).transmission,
          "stability control");
    o = before;
    o.drag_damage = false;
    check(changed_options(before, o).damage && !changed_options(before, o).stability_control, "damage");
}

NFSU_TEST(pause_option_effects) {
    const GameOptions before;
    check(!changed_options(before, before).any(), "ohne Änderung nichts zu tun");
    GameOptions o = before;
    o.volume[size_t(VolumeKind::Music)] = 3;
    RaceOptionEffects e = changed_options(before, o);
    check(e.volumes && !e.camera && !e.hud && !e.bindings && !e.transmission && !e.jump_camera, "Lautstärke");
    o = before;
    o.drive_camera = 2;
    check(changed_options(before, o).camera && !changed_options(before, o).jump_camera, "Kamera");
    o = before;
    o.jump_camera = 0;
    check(changed_options(before, o).jump_camera, "Sprungkamera");
    o = before;
    o.manual_transmission = true;
    check(changed_options(before, o).transmission, "Schaltung");
    aid_effects(before);
    for (bool GameOptions::* flag :
         {&GameOptions::hud_gauges, &GameOptions::hud_position, &GameOptions::hud_leader_board,
          &GameOptions::hud_lap_info, &GameOptions::hud_score, &GameOptions::hud_mirror}) {
        o = before;
        o.*flag = !(before.*flag);
        check(changed_options(before, o).hud, "Anzeige-Schalter");
    }
    o = before;
    o.bindings.bind_key(GameAction::Throttle, 0, 'W');
    check(changed_options(before, o).bindings, "Belegung");

    Settings s;
    s.options.hud_gauges = false;
    s.options.hud_lap_info = false;
    const std::string ini = format_settings(s, "");
    check(ini.find("hud_gauges = off") != std::string::npos && ini.find("hud_position = on") != std::string::npos,
          "die Anzeige-Schalter stehen in nfsu.ini");
    Settings back;
    parse_settings(ini, back);
    check(!back.options.hud_gauges && !back.options.hud_lap_info && back.options.hud_position &&
              back.options.hud_leader_board,
          "und werden wieder gelesen");

    hud::HudSettings h;
    hud::apply_hud_options(GameOptions(), h);
    check(h.features == hud::HudSettings().features && h.saved_map_mode == 1 && h.leader_board,
          "Vorgaben wie die der Anzeige");
    hud::HudState state;
    state.racers = 4;
    state.board.push_back({"Player", 0, true});
    const uint32_t all = hud::compute_hud_mask(state, h).lo;
    check((all & 0x40) && (all & 0x200) && (all & 0x400) && (all & 0x800000) && (all & 1), "alles an");
    GameOptions none;
    none.hud_gauges = none.hud_position = none.hud_leader_board = none.hud_lap_info = false;
    none.track_map = TrackMapMode::Off;
    hud::apply_hud_options(none, h);
    const hud::HudMask m = hud::compute_hud_mask(state, h);
    check(!(m.lo & (0x40u | 0x200u | 0x400u | 0x800000u | 1u)) && !(m.hi & 0x40000), "alles aus");
}

NFSU_TEST_DATA(pause_hud_options) {
    const std::vector<FengPackage> packages = hud::load_ingame_packages(game_dir);
    hud::HudModel model(hud::single_race_package(packages));
    hud::HudState state;
    state.racers = 4;
    state.position = 2;
    state.laps_total = 2;
    model.update(state, 0.1f);
    const hud::HudScreen& s = model.screen();
    const int needle = s.find("3rdPersonNeedle"), position = s.find("RacePositionNumber"), lap = s.find("LapNumber");
    check(s.visible(needle) && s.visible(position) && s.visible(lap), "Tacho, Platz und Runde sichtbar");
    GameOptions o;
    o.hud_gauges = o.hud_position = o.hud_lap_info = false;
    model.set_options(o);
    model.update(state, 0.1f);
    check(!s.visible(needle) && !s.visible(position) && !s.visible(lap), "im laufenden Rennen ausgeblendet");
    model.set_options(GameOptions());
    model.update(state, 0.1f);
    check(s.visible(needle) && s.visible(position) && s.visible(lap), "und wieder da");
}

static void car_rows(PauseMenu& menu, const Settings& settings) {
    // CAR
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Accept);
    press(menu, MenuKey::Right);
    check(settings.options.manual_transmission && menu.take_effects().transmission, "Handschaltung");
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Right);
    check(!settings.options.stability_control && menu.take_effects().stability_control &&
              text_of(menu.player(), "OptionData_2") == "Off",
          "stability control off at once");
}

static void split_time_row(PauseMenu& menu, const Settings& settings) {
    press(menu, MenuKey::Right);
    check(settings.options.split_time == SplitTimeMode::LapRecord &&
              text_of(menu.player(), "OptionData_1") == "Lap Record" && menu.take_effects().hud,
          "Split Time: Right goes forward");
    press(menu, MenuKey::Left, 2);
    check(settings.options.split_time == SplitTimeMode::Off && text_of(menu.player(), "OptionData_1") == "Off",
          "and Left wraps to Off");
}

NFSU_TEST_DATA(pause_menu_flow) {
    const LanguageTable language = english(game_dir);
    Settings settings;
    PauseMenu menu(PauseMenu::load_packages(game_dir), language, settings, {});
    menu.update(3000);

    // Die Liste: Resume, Restart, Options, Leave Race.
    const uint32_t labels[4] = {0xf6601088, 0x80833fc2, 0xb34993c9, 0x2086fd56};
    for (int i = 0; i < 4; ++i) {
        const int o = object(menu.player(), "OptionName_" + std::to_string(i + 1));
        check(o >= 0 && menu.player().state(size_t(o)).label_hash == labels[i], "Beschriftung " + std::to_string(i));
    }
    check(focused(menu.player()) == "OptionName_1", "Fokus auf Resume Race");
    press(menu, MenuKey::Accept);
    check(menu.take_action() == PauseAction::Resume && menu.take_action() == PauseAction::None, "Resume Race");
    press(menu, MenuKey::Down);
    confirm(menu);
    check(menu.take_action() == PauseAction::Restart, "Restart");
    press(menu, MenuKey::Down, 2);
    confirm(menu);
    check(menu.take_action() == PauseAction::Leave, "Leave Race");
    press(menu, MenuKey::Back);
    check(menu.take_action() == PauseAction::None, "die Rücktaste tut auf der Liste nichts");
    escape(menu);
    check(menu.take_action() == PauseAction::Resume, "Escape setzt fort");

    menu.open();
    press(menu, MenuKey::Down, 2);
    check(focused(menu.player()) == "OptionName_3", "Options ist wählbar");
    menu.take_sounds();
    press(menu, MenuKey::Accept);
    check(menu.in_options() && menu.player().package().name == "MU_PauseOptionsSelector.fng", "Rubrikenwahl");
    check(menu.take_sounds() == std::vector<UiSound>{UiSound::Select}, "Auswahlton");
    check(!shown(menu.player(), "Debug"), "Debug bleibt aus");
    for (const char* name : {"Audio", "Camera", "Car", "Controller", "Display", "Hud"}) {
        check(focused(menu.player()) == name, std::string("Fokus ") + name);
        press(menu, MenuKey::Down);
    }
    check(focused(menu.player()) == "Audio", "umlaufend zurück auf Audio");

    // AUDIO: Volume, Music, Speech and Movie auf Schiebereglern, sofort wirksam.
    press(menu, MenuKey::Accept);
    check(menu.player().package().name == "MU_PauseOptions_PC.fng" && focused(menu.player()) == "OptionName_1",
          "Audio offen");
    check(text_of(menu.player(), "OptionTitle") == "Audio", "Titel: " + text_of(menu.player(), "OptionTitle"));
    check(text_of(menu.player(), "OptionNametext_2").find("Music") == 0 &&
              text_of(menu.player(), "OptionNametext_3").find("Speech") == 0,
          "Zeilen: " + text_of(menu.player(), "OptionNametext_2") + ", " + text_of(menu.player(), "OptionNametext_3"));
    check(shown(menu.player(), "Slider_4") && shown(menu.player(), "Slider_5") && shown(menu.player(), "Slider_3") &&
              !shown(menu.player(), "OptionName_4") && !shown(menu.player(), "Slider_1"),
          "drei Zeilen mit Reglern");
    const float before = knob_x(menu.player(), "Slider_4");
    press(menu, MenuKey::Left, 3);
    check(settings.options.volume[size_t(VolumeKind::Master)] == 6, "Volume auf 6");
    check(knob_x(menu.player(), "Slider_4") < before, "der Regler wandert nach links");
    RaceOptionEffects e = menu.take_effects();
    check(e.volumes && !e.camera && !e.hud && !e.bindings, "nur Ton neu setzen");
    OptionsChanges changes = menu.take_changes();
    check(changes.audio && changes.save, "nfsu.ini schreiben");
    check(!menu.take_effects().any(), "einmal gemeldet");
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Left);
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Left, 2);
    check(settings.options.volume[size_t(VolumeKind::Music)] == 8 &&
              settings.options.volume[size_t(VolumeKind::Speech)] == 7,
          "Musik 8, Sprache 7");
    escape(menu);
    check(menu.player().package().name == "MU_PauseOptionsSelector.fng" && menu.take_changes().save,
          "Escape: eine Ebene zurück");

    // CAMERA
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Accept);
    menu.take_effects();
    press(menu, MenuKey::Right);
    check(settings.options.drive_camera == 1 && menu.take_effects().camera, "Close");
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Left, 2);
    check(settings.options.jump_camera == 0 && menu.take_effects().jump_camera, "Sprungkamera aus");
    press(menu, MenuKey::Back);

    car_rows(menu, settings);
    press(menu, MenuKey::Back);
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Accept);
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Right);
    check(!settings.options.vibration && menu.take_changes().save, "Vibration off");

    // CONTROLLER: Belegung auf den Paketen des Hauptmenüs.
    press(menu, MenuKey::Up);
    press(menu, MenuKey::Accept);
    check(menu.player().package().name == "PC_keyboard_config.fng" && menu.hides_hud(),
          "Tastenbelegung offen, ohne Anzeige dahinter");
    press(menu, MenuKey::Down, 2);
    press(menu, MenuKey::Accept);
    check(menu.capturing(), "wartet auf eine Taste");
    menu.capture_key('W');
    check(!menu.capturing() && settings.options.bindings[GameAction::Throttle].keys[0] == 'W' &&
              menu.take_effects().bindings && menu.take_changes().save,
          "W liegt auf Gas");
    escape(menu);
    check(menu.player().package().name == "MU_PauseOptions_PC.fng", "zurück zu Controller");
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Right);
    check(settings.options.vibration, "Vibration on again");
    press(menu, MenuKey::Back);

    press(menu, MenuKey::Down);

    // With the bumper camera Display has a fourth row, "Rearview Mirror" (0x4c1f43), off at first.
    menu.set_mirror_row(true);
    press(menu, MenuKey::Accept);
    press(menu, MenuKey::Down, 3);
    check(text_of(menu.player(), "OptionNametext_4").find("Rearview") == 0 && !settings.options.hud_mirror,
          "mirror row: " + text_of(menu.player(), "OptionNametext_4"));
    press(menu, MenuKey::Right);
    check(settings.options.hud_mirror && menu.take_effects().hud, "mirror on");
    press(menu, MenuKey::Right);
    check(!settings.options.hud_mirror, "and off again");
    press(menu, MenuKey::Back);
    menu.set_mirror_row(false);

    // HUD
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Accept);
    split_time_row(menu, settings);
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Right);
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Right);
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Right);
    press(menu, MenuKey::Down);
    press(menu, MenuKey::Right);
    check(!settings.options.hud_position && !settings.options.hud_leader_board && !settings.options.hud_lap_info &&
              !settings.options.hud_score,
          "Platz, Rangliste, Runden, Score aus");
    check(menu.take_effects().hud, "Anzeige neu setzen");
    escape(menu);
    escape(menu);
    check(!menu.in_options() && focused(menu.player()) == "OptionName_3", "zurück auf der Liste bei Options");
    check(menu.take_action() == PauseAction::None, "das Rennen steht noch");
    escape(menu);
    check(menu.take_action() == PauseAction::Resume, "weiter");

    // Alles liegt in den Einstellungen, die die App als nfsu.ini schreibt.
    Settings loaded;
    parse_settings(format_settings(settings, ""), loaded);
    check(loaded.options.volume == settings.options.volume && loaded.options.bindings == settings.options.bindings &&
              loaded.options.manual_transmission && loaded.options.drive_camera == 1 && !loaded.options.hud_position,
          "Rundlauf über nfsu.ini");
}

// 0x4cdcf0 and 0x4cddb0: MU_PauseConfirm.fng asks with Cancel chosen, Cancel and Escape go back to the list.
NFSU_TEST_DATA(pause_menu_asks_first) {
    const LanguageTable language = english(game_dir);
    Settings settings;
    PauseMenu menu(PauseMenu::load_packages(game_dir), language, settings, {});
    const auto asks = [&](LeaveCost cost, uint32_t text) {
        menu.set_leave_cost(cost);
        press(menu, MenuKey::Accept);
        const PackagePlayer* q = menu.dialog();
        check(q && q->package().name == "MU_PauseConfirm.fng" && menu.take_action() == PauseAction::None, "it asks");
        if (!q) return;
        check(q->state(size_t(object(*q, "message_blurb"))).label_hash == text && language.find(text), "its text");
        check(focused(*q) == "button2", "Cancel is chosen");
    };
    for (const char* row : {"OptionName_2", "OptionName_4"}) {
        while (focused(menu.player()) != row) press(menu, MenuKey::Down);
        const uint32_t text = std::string(row) == "OptionName_2" ? 0xe1a57d51 : 0x7d11e4d1;
        asks(LeaveCost::Loss, text);
        press(menu, MenuKey::Accept);
        check(!menu.dialog() && menu.take_action() == PauseAction::None && focused(menu.player()) == row, "Cancel");
        asks(LeaveCost::Loss, text);
        escape(menu);
        check(!menu.dialog() && menu.take_action() == PauseAction::None, "Escape means no");
    }
    const std::pair<LeaveCost, uint32_t> others[] = {
        {LeaveCost::Nothing, 0x7e9ccc8f}, {LeaveCost::Series, 0x5fca71b2}, {leave_cost(tournament()), 0x0a1048ab}};
    for (const auto& [cost, text] : others) asks(cost, text), escape(menu);
}

NFSU_TEST_DATA(pause_menu_drag) {
    const LanguageTable language = english(game_dir);
    // Im Drag ist die Schaltung fest.
    Settings drag_settings;
    PauseMenu drag(PauseMenu::load_packages(game_dir), language, drag_settings, {StyleMode::Drag});
    press(drag, MenuKey::Down, 2);
    press(drag, MenuKey::Accept);
    press(drag, MenuKey::Down, 2);
    press(drag, MenuKey::Accept);
    check(text_of(drag.player(), "OptionNametext_1") == "Shift Assist:", "Drag: Shift Assist");
    press(drag, MenuKey::Right);
    check(!drag_settings.options.shift_assist && drag.take_effects().transmission &&
              text_of(drag.player(), "OptionData_1") == "Off",
          "shift assist off");
    check(!drag_settings.options.manual_transmission, "Schaltung unverändert");
}

// 0x4c1dc0: the row "Damage" stands only in a drag race; ours has the two driving aids above it.
NFSU_TEST_DATA(pause_menu_drag_damage) {
    const LanguageTable language = english(game_dir);
    for (const bool drag : {true, false}) {
        Settings settings;
        PauseMenu menu(PauseMenu::load_packages(game_dir), language, settings,
                       {drag ? StyleMode::Drag : StyleMode::Circuit});
        press(menu, MenuKey::Down, 2);
        press(menu, MenuKey::Accept);
        press(menu, MenuKey::Down, 2);
        press(menu, MenuKey::Accept);
        check((text_of(menu.player(), "OptionNametext_3") == "Damage:") == drag, "row only in a drag race");
        if (!drag) continue;
        check(settings.options.drag_damage && text_of(menu.player(), "OptionData_3") == "On", "on by default");
        press(menu, MenuKey::Down, 2);
        press(menu, MenuKey::Right);
        check(!settings.options.drag_damage && menu.take_effects().damage &&
                  text_of(menu.player(), "OptionData_3") == "Off",
              "off");
        press(menu, MenuKey::Right);
        check(settings.options.drag_damage && menu.take_effects().damage, "on again");
    }
}

// 0x4be510: the row of the camera has a fourth choice in a drag race.
NFSU_TEST_DATA(pause_menu_drag_cameras) {
    const LanguageTable language = english(game_dir);
    for (const bool drag : {true, false}) {
        Settings settings;
        PauseMenu menu(PauseMenu::load_packages(game_dir), language, settings,
                       {drag ? StyleMode::Drag : StyleMode::Circuit});
        press(menu, MenuKey::Down, 2);
        press(menu, MenuKey::Accept);
        press(menu, MenuKey::Down);
        press(menu, MenuKey::Accept);
        menu.take_effects();
        press(menu, MenuKey::Left);  // from Far round to the last choice
        const std::string last = text_of(menu.player(), "OptionData_1");
        check(settings.options.drag_cameras == drag && settings.options.drive_camera == (drag ? 0 : 2),
              "last choice: " + last);
        check((last == "Drag Cameras") == drag && menu.take_effects().camera, "shown at once");
        press(menu, MenuKey::Right);
        check(!settings.options.drag_cameras && settings.options.drive_camera == 0, "Right goes on to Far");
    }
}

namespace {

// The pages write every time as the original does in this language: 0x49a2d3 and 0x49a327 in the table of places,
// 0x49d544 and 0x49d6d9 in the drag statistics.
void check_result_times(const RaceSimulation& sim, const LanguageTable& language, TimeStyle style) {
    const ResultTexts texts{language, style};
    const std::vector<ResultRow> rows = race_result_rows(sim, nullptr, texts);
    int32_t winner = 0;
    for (size_t k = 0; k < sim.racer_count(); ++k)
        if (sim.race().racer(k).position == 1) winner = race_ticks(sim.race().racer(k).finish_time);
    for (size_t k = 0; k < sim.racer_count(); ++k) {
        const RacerStatus& s = sim.race().racer(k);
        if (!s.finished || s.retired) continue;
        const int32_t time = race_ticks(s.finish_time);
        const ResultRow& row = rows[size_t(s.position - 1)];
        const DragStats stats = race_drag_stats(sim, nullptr, k, texts);
        check(row.time == format_race_time(time, 0, style), "time on the results: " + row.time);
        check(stats.time == format_race_time(time, kTimeZeros, style), "time in the statistics: " + stats.time);
        if (s.position == 1) {
            check(stats.behind == to_utf8(*language.find(0x61c9b7a2)), "nobody ahead: " + stats.behind);
            continue;
        }
        const std::string gap = format_race_time(time - winner, kTimePlus, style);
        check(row.lead == gap && stats.behind == gap, "gap: " + row.lead + ", " + stats.behind);
    }
}

}  // namespace

NFSU_TEST_DATA(results_quick_race) {
    const Fpu24 fpu;
    const LanguageTable language = english(game_dir);
    RaceSetup setup;
    setup.track_id = 1201;
    setup.laps = 1;
    setup.mode = DriveMode::Drag;
    setup.difficulty = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    for (int step = 0; step < 60 * 200 && sim.race().state() != RaceState::Finished; ++step) {
        sim.update(1.0f / 60.0f);
        sim.take_events();
    }
    const std::vector<ResultRow> rows = race_result_rows(sim, nullptr, {language});
    check(rows.size() == sim.racer_count(), "eine Zeile je Fahrer");
    int players = 0;
    for (const ResultRow& r : rows) players += r.name == "Player";
    check(players == 1, "genau ein Spieler");
    int winners = 0;
    for (size_t k = 0; k < sim.racer_count(); ++k) {
        const RacerStatus& s = sim.race().racer(k);
        const ResultRow& row = rows[size_t(s.position - 1)];
        check(row.car == sim.racer(k).car, "Zeilen nach Platz");
        if (s.position == 1) {
            ++winners;
            check(s.finished && row.time == format_race_time(race_ticks(s.finish_time), 0, TimeStyle::Points) &&
                      row.lead.empty(),
                  "Sieger mit Zeit, ohne Abstand: " + row.time);
        } else if (s.finished && !s.retired) {
            check(row.lead.compare(0, 1, "+") == 0, "Abstand zum Ersten: " + row.lead);
        }
    }
    check(winners == 1, "ein Sieger");
    for (const char* name : {"English", "German", "French"}) {
        const LanguageTable texts =
            LanguageTable::load(ChunkFile::load(path_join(game_dir, std::string("Languages/") + name + ".bin")));
        check_result_times(sim, texts, find_language(name)->time_style);
    }
    check(format_result_time(75.5) == "1:15.50", "Zeitformat");
    const ResultTexts alex{language, TimeStyle::Points, "Alex"};
    int named = 0;
    for (const ResultRow& r : race_result_rows(sim, nullptr, alex)) named += r.name == "Alex";
    check(named == 1 && race_drag_stats(sim, nullptr, 0, alex).name == "Alex" &&
              race_drag_stats(sim, nullptr, 1, alex).name != "Alex",
          "der Profilname steht in Ergebnis und Statistik");
    Screens profiled(game_dir);
    ResultsFlow mine(profiled.show(), sim, nullptr, alex);
    bool listed = false;
    for (int i = 1; i <= 4; ++i) listed = listed || text_of(*profiled.player, "Name" + std::to_string(i)) == "Alex";
    check(listed, "und auf der Ergebnisseite");

    // Ergebnis, Schaltstatistik (links und rechts durch die Fahrer), dann ins Menü.
    Screens screens(game_dir);
    ResultsFlow flow(screens.show(), sim, nullptr, {language});
    check(flow.page() == ResultsFlow::Page::Results && text_of(*screens.player, "Name1") == rows[0].name &&
              text_of(*screens.player, "Time1") == rows[0].time,
          "Ergebnisseite gefüllt");
    check(!flow.update({}, 1.0f) && flow.page() == ResultsFlow::Page::Results, "ohne Taste bleibt die Seite");
    check(!flow.update(accept(), 0.1f) && flow.page() == ResultsFlow::Page::DragStats && flow.stats_racer() == 0,
          "Drag: Statistik des Spielers");
    ResultsKeys left, right;
    left.left = true;
    right.right = true;
    flow.update(right, 0.1f);
    check(flow.stats_racer() == 1, "rechts: nächster Fahrer");
    flow.update(left, 0.1f);
    flow.update(left, 0.1f);
    check(flow.stats_racer() == sim.racer_count() - 1, "links vom Spieler: der letzte");
    const std::optional<ResultsExit> exit = flow.update(accept(), 0.1f);
    check(exit && *exit == ResultsExit::Menu, "Schnellrennen: zurück ins Menü");

    // Prüfläufe: die Seiten laufen allein weiter.
    ResultsFlow alone(screens.show(), sim, nullptr, {language});
    alone.set_auto_advance(2.0f);
    check(!alone.update({}, 1.5f) && alone.page() == ResultsFlow::Page::Results, "noch nicht");
    check(!alone.update({}, 1.0f) && alone.page() == ResultsFlow::Page::DragStats, "nach 2 s weiter");
    const std::optional<ResultsExit> done = alone.update({}, 2.5f);
    check(done && *done == ResultsExit::Menu, "bis ins Menü");
}

NFSU_TEST_DATA(results_tournament_pages) {
    const LanguageTable language = english(game_dir);
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    const RaceSimulation sim(game_dir, setup);
    Screens screens(game_dir);

    CareerRun run = tournament();
    run.record_stage(player_first());
    ResultsFlow flow(screens.show(), sim, &run, {language});
    check(text_of(*screens.player, "Name1") == "Player", "Etappenwertung nach Platz");
    check(!flow.update(accept(), 0.1f) && flow.page() == ResultsFlow::Page::Standings, "dann die Gesamtwertung");
    check(!flow.update(accept(), 0.1f) && flow.page() == ResultsFlow::Page::Menu, "dann das Menü");
    std::optional<ResultsExit> exit = flow.update(accept(), 0.1f);  // Fokus auf Next Race
    check(exit && *exit == ResultsExit::RunStage && run.stage_index() == 1 && !run.stage_recorded(),
          "Next Race: nächste Etappe");

    run.record_stage(player_first());
    ResultsFlow last(screens.show(), sim, &run, {language});
    last.update(accept(), 0.1f);
    last.update(accept(), 0.1f);
    exit = last.update(accept(), 0.1f);  // Fokus auf Button1 = Continue
    check(exit && *exit == ResultsExit::LeaveEvent, "letzte Etappe: Continue verlässt das Event");
}

namespace {

// The keys of the autopilot from the first page to the end of the menu. Nothing: he does not get out.
std::optional<ResultsExit> autopilot_answers(const RaceSimulation& sim, Screens& screens, CareerRun& run,
                                             const LanguageTable& language, autopilot::Autopilot& pilot) {
    ResultsFlow flow(screens.show(), sim, &run, {language});
    autopilot::Scene scene;
    scene.race = &sim;
    scene.results = &flow;
    scene.run = &run;
    for (int i = 0; i < 40; ++i) {
        const autopilot::Input in = pilot.update(scene, 0.6f);
        ResultsKeys keys;
        keys.up = in.key == MenuKey::Up;
        keys.down = in.key == MenuKey::Down;
        keys.accept = in.key == MenuKey::Accept;
        if (const std::optional<ResultsExit> exit = flow.update(keys, 0.6f)) return exit;
    }
    return std::nullopt;
}

}  // namespace

// Without the over-car he lost a tournament for the first time and went up and down in the menu for an hour of game
// time, the first button is at the bottom (NFS-6534).
NFSU_TEST_DATA(autopilot_drives_lost_tournament_race_again) {
    const LanguageTable language = english(game_dir);
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    const RaceSimulation sim(game_dir, setup);
    Screens screens(game_dir);
    CareerRun run = tournament();
    autopilot::Autopilot pilot{autopilot::Settings{}};
    const std::vector<StageRow> player_last = {
        {100, 1, true, 90.0}, {101, 2, true, 91.0}, {102, 3, true, 92.0}, {0, 4, true, 93.0}};
    const auto answer = [&] {
        const std::optional<ResultsExit> exit = autopilot_answers(sim, screens, run, language, pilot);
        pilot.mode_changed();
        return exit;
    };
    run.record_stage(player_last);
    check(answer() == ResultsExit::RunStage && run.stage_index() == 0, "a lost race is driven again");
    run.record_stage(player_first());
    check(answer() == ResultsExit::RunStage && run.stage_index() == 1, "after a win comes the next race");
    run.record_stage(player_last);
    check(answer() == ResultsExit::RunStage && run.stage_index() == 1, "the last race too is driven again");
    run.record_stage(player_first());
    check(answer() == ResultsExit::LeaveEvent && run.player_won(), "then the tournament is won");
    check(pilot.tally().repeated == 2 && !pilot.failed(), "two repeats");
}

namespace {

MenuPointer pressed_at(float x, float y) {
    MenuPointer p;
    p.x = x;
    p.y = y;
    p.inside = p.moved = p.clicked = true;
    return p;
}

}  // namespace

// The same pages with the mouse: bar at the bottom left, buttons of the menu, "QUIT TO WINDOWS ?".
NFSU_TEST_DATA(menu_mouse_results) {
    const LanguageTable language = english(game_dir);
    std::vector<Font> fonts = load_fonts(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    for (const Font& f : load_fonts(ChunkFile::load(path_join(game_dir, "Global/GLOBALA.BUN")))) fonts.push_back(f);
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    const RaceSimulation sim(game_dir, setup);
    const std::vector<FengPackage> packages = hud::load_ingame_packages(game_dir);
    Screens screens(game_dir);
    CareerRun run = tournament();
    run.record_stage(player_first());
    ResultsFlow flow(screens.show(), sim, &run, {language});
    flow.set_bar(find_package(packages, "PC_menubar.fng"), find_package(packages, "GenericDialog.fng"));

    const auto click = [&](const PackagePlayer* on, const std::string& name) {
        const MenuMouse measure({}, &fonts, &language);
        const std::optional<MenuRect> r = on ? measure.rect(*on, object(*on, name)) : std::optional<MenuRect>();
        check(r.has_value(), name + " is on the screen");
        if (!r) return std::optional<ResultsExit>();
        const MenuPointer p = pressed_at((r->x0 + r->x1) / 2, (r->y0 + r->y1) / 2);
        return flow.update(flow.point(p, &fonts), 0.1f);
    };
    flow.update(flow.point(pressed_at(0, 0), &fonts), 0.1f);
    check(flow.page() == ResultsFlow::Page::Results, "a click on the table does nothing");
    click(flow.bar(), "Quit_button");
    check(flow.question() && focused(*flow.question()) == "button2", "QUIT asks, Cancel chosen");
    check(!click(flow.question(), "button2") && !flow.question(), "Cancel goes back to the page");
    click(flow.bar(), "Next_button");
    check(flow.page() == ResultsFlow::Page::Standings, "NEXT: standings");
    click(flow.bar(), "Next_button");
    check(flow.page() == ResultsFlow::Page::Menu, "NEXT: menu");
    const std::string next = focused(*screens.player);
    std::optional<ResultsExit> exit = click(screens.player.get(), next);
    check(exit && *exit == ResultsExit::RunStage, "a click on Next Race drives the next stage");

    ResultsFlow last(screens.show(), sim, &run, {language});
    last.set_bar(find_package(packages, "PC_menubar.fng"), find_package(packages, "GenericDialog.fng"));
    last.point(pressed_at(-251, 226), &fonts);
    MenuPointer over_ok = pressed_at(-115, 33);
    over_ok.clicked = false;
    last.point(over_ok, &fonts);
    exit = last.update(accept(), 0.1f);
    check(exit && *exit == ResultsExit::Quit, "OK ends the game");
}
