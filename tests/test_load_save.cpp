// Options and save games per player profile (config/profile_options.h, game/profiles.h) and the screens SAVE/LOAD
// (PC_LoadSave.fng) and TRAILERS on the original packages.
#include <string>
#include <utility>

#include "assets/chunk.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "game/profiles.h"
#include "temp_folder.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;
using nfsu::test::TempFolder;
using Screen = FrontEndFlow::Screen;

namespace {

constexpr size_t kMusic = size_t(VolumeKind::Music);

Career empty_career() {
    return Career(std::vector<CareerEvent>{});
}
Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

std::string text(const PackagePlayer& p, const std::string& name) {
    const int o = find_named(p, name);
    return o < 0 ? std::string() : to_utf8(p.state(size_t(o)).text);
}
uint32_t label(const PackagePlayer* p, const std::string& name) {
    const int o = p ? find_named(*p, name) : -1;
    return o < 0 ? 0 : p->state(size_t(o)).label_hash;
}
bool shown(const PackagePlayer& p, const std::string& name) {
    const int o = find_named(p, name);
    return o >= 0 && p.state(size_t(o)).visible;
}
std::string focused(const PackagePlayer& p) {
    return p.focus() < 0 ? std::string() : p.package().objects[size_t(p.focus())].name;
}
void press(FrontEndFlow& flow, MenuKey key, int times = 1) {
    for (int i = 0; i < times; ++i) {
        flow.press(key);
        flow.update(20);
    }
}
void type(FrontEndFlow& flow, const std::string& s) {
    for (const char c : s) flow.type_char(c);
}
void say_yes(FrontEndFlow& flow) {
    press(flow, MenuKey::Left);
    press(flow, MenuKey::Accept);
}
// Main menu (focus on QUICK RACE or OPTIONS) to a category of OPTIONS.
void open_category(FrontEndFlow& flow, int entry) {
    if (focused(flow.player()) != "Options") press(flow, MenuKey::Down, 3);
    press(flow, MenuKey::Accept);
    press(flow, MenuKey::Down, entry);
    press(flow, MenuKey::Accept);
}

// One start of the program: settings from "nfsu.ini", the profiles of the folder.
struct Session {
    Settings settings;
    Career career;
    Profiles profiles;
    FrontEndFlow flow;

    Session(const std::string& game_dir, const TempFolder& dir)
        : career(load_career(game_dir)), profiles(dir.path()), flow(FrontEndFlow::load(game_dir)) {
        load_settings(dir.file("nfsu.ini"), settings);
        profiles.set_ini_options(settings.options);
        flow.set_settings(&settings);
        flow.set_career(&career);
        flow.set_skip_prolog(true);
        flow.set_profiles(&profiles);
        flow.update(3000);
    }
    // What the app does with a change.
    void save() {
        if (flow.take_option_changes().save) profiles.save_options(settings.options);
    }
};

std::string row(const FrontEndFlow& flow, const std::string& name) {
    return text(flow.player(), name);
}
// A new profile with a career, its list of save games open: OPTIONS, SAVE/LOAD, "Save".
void open_save_games(Session& s) {
    press(s.flow, MenuKey::Accept);
    type(s.flow, "Max\r");
    s.career.new_game("MIATA", 1, 100);
    s.profiles.save(s.career);
    open_category(s.flow, 6);
    press(s.flow, MenuKey::Accept);
}

}  // namespace

NFSU_TEST(profile_options_text) {
    GameOptions ini;
    ini.volume[kMusic] = 4;
    ProfileOptions p = parse_profile_options("", &ini);
    check(p.options.volume[kMusic] == 4 && p.ini.volume[kMusic] == 4, "no file: the values of nfsu.ini");
    p.options.volume[kMusic] = 7;
    p.options.speed_in_mph = true;
    p.options.songs.random = !ini.songs.random;
    std::swap(p.options.songs.entries[0], p.options.songs.entries[1]);
    p.options.own_songs["a.mp3"] = SongMode::Off;
    p.options.bindings.bind_key(GameAction::Throttle, 0, 'W');
    const std::string file = format_profile_options(p);

    ProfileOptions back = parse_profile_options(file, &ini);
    for (const OptionField& f : option_fields())
        check(option_value(back.options, f.key) == option_value(p.options, f.key), std::string("round trip ") + f.key);
    check(format_songs(back.options.songs) == format_songs(p.options.songs) &&
              back.options.songs.random != ini.songs.random && back.options.own_songs == p.options.own_songs,
          "the songs of EA Trax belong to the profile too");
    check(parse_profile_options(file, nullptr).options.volume[kMusic] == 7, "hidden run: as saved");

    // The launcher changes nfsu.ini afterwards.
    ini.volume[kMusic] = 1;
    back = parse_profile_options(file, &ini);
    check(back.options.volume[kMusic] == 1 && back.options.speed_in_mph &&
              back.options.bindings[GameAction::Throttle].keys[0] == 'W',
          "what the launcher changed wins, the rest stays with the profile");
    ini.bindings.bind_key(GameAction::Brake, 0, 'W');
    back = parse_profile_options(file, &ini);
    check(back.options.bindings == ini.bindings, "controls change as a whole: no key for two actions");
    p.ini = ini;
    ini.second_bindings.bind_key(GameAction::Throttle, 0, 'I');
    back = parse_profile_options(format_profile_options(p), &ini);
    check(back.options.second_bindings == ini.second_bindings && back.options.bindings == p.options.bindings,
          "a new key of player 2 leaves the keys of player 1 in the profile alone");
    back = parse_profile_options("volume_music = 99\nnonsense\nini.volume_music = x\n", &ini);
    check(back.options.volume[kMusic] == 1, "invalid lines change nothing");
}

NFSU_TEST(profile_save_slots) {
    const TempFolder dir("nfsu_test_slots");
    Career career = empty_career();
    Profiles profiles(dir.path());
    check(!profiles.slot(0) && !profiles.slot_used(0) && !profiles.write_slot(0, "x", career) &&
              !profiles.read_slot(0, career) && !profiles.save_options(GameOptions()),
          "nothing without a profile");
    profiles.create("Max", career);
    career.new_game("MIATA", 1, 100);
    check(profiles.write_slot(2, "Before the final", career) && profiles.slot_used(2) && !profiles.slot_used(1),
          "save game 3 written");
    const std::optional<SaveSlot> s = profiles.slot(2);
    check(s && s->name == "Before the final" && s->date.size() == 16 && s->date[4] == '-' && s->date[13] == ':',
          "name and date: " + (s ? s->date : std::string("-")));
    check(!profiles.write_slot(kSaveSlots, "x", career) && !profiles.write_slot(-1, "x", career) &&
              !profiles.write_slot(0, "", career),
          "eight save games, each with a name");

    career.new_game("GOLF", 2, 0);
    check(profiles.read_slot(2, career) && career.car() == "MIATA", "loaded");
    career.new_game("GOLF", 2, 0);
    dir.write("profile-Max-save-3.txt", "nfsu-save 1\nx\ny\nbroken");
    check(!profiles.read_slot(2, career) && career.car() == "GOLF", "a damaged save game leaves the career alone");
    dir.write("profile-Max-save-3.txt", "broken");
    check(!profiles.slot(2) && profiles.slot_used(2), "without a header: no name, but the file counts");

    GameOptions o;
    o.volume[kMusic] = 3;
    check(profiles.save_options(o) && file_exists(profiles.options_path("Max")), "options written");
    profiles.create("Eva", career);
    check(!profiles.slot_used(2) && profiles.options().volume[kMusic] == GameOptions().volume[kMusic],
          "another profile has neither");
    check(profiles.remove("Max") && !file_exists(dir.file("profile-Max-save-3.txt")) &&
              !file_exists(profiles.options_path("Max")),
          "deleting a profile takes both along");
}

// Two profiles keep different settings after a restart; profile and nfsu.ini from before this version still load.
NFSU_TEST_DATA(options_per_profile) {
    const TempFolder dir("nfsu_test_fe_options");
    dir.write("nfsu.ini", "volume_music = 5\nspeed_units = mph\n");
    Career old = load_career(game_dir);
    old.new_game("MIATA", 1, 0);
    dir.write("profiles.txt", "Max\n");
    dir.write("profile-Max.txt", old.save());
    {
        Session s(game_dir, dir);
        press(s.flow, MenuKey::Accept);
        check(s.profiles.current() == "Max" && s.career.active() && s.career.car() == "MIATA",
              "the old save of a profile loads");
        check(s.settings.options.volume[kMusic] == 5 && s.settings.options.speed_in_mph, "with the values of nfsu.ini");
        check(s.flow.take_option_changes().audio, "the app hears about the volumes");
        open_category(s.flow, 0);
        press(s.flow, MenuKey::Down, 2);
        press(s.flow, MenuKey::Right, 3);
        s.save();
        press(s.flow, MenuKey::Back, 2);
        press(s.flow, MenuKey::Back);
        say_yes(s.flow);
        press(s.flow, MenuKey::Up);
        press(s.flow, MenuKey::Accept);
        type(s.flow, "Eva\r");
        check(s.profiles.current() == "Eva" && s.settings.options.volume[kMusic] == 5,
              "a new profile starts with nfsu.ini, not with Max's volume");
        open_category(s.flow, 0);
        press(s.flow, MenuKey::Down, 2);
        press(s.flow, MenuKey::Left, 4);
        s.save();
    }
    Session s(game_dir, dir);
    press(s.flow, MenuKey::Accept);
    check(s.profiles.current() == "Eva" && s.settings.options.volume[kMusic] == 1, "restart: Eva 1");
    press(s.flow, MenuKey::Back);
    say_yes(s.flow);
    press(s.flow, MenuKey::Down);
    press(s.flow, MenuKey::Accept);
    check(s.profiles.current() == "Max" && s.settings.options.volume[kMusic] == 8, "restart: Max 8");
    check(dir.read("nfsu.ini") == "volume_music = 5\nspeed_units = mph\n", "nfsu.ini untouched");
}

NFSU_TEST_DATA(load_save_screen) {
    const TempFolder dir("nfsu_test_fe_slots");
    Session s(game_dir, dir);
    FrontEndFlow& flow = s.flow;
    open_save_games(s);
    check(flow.screen() == Screen::LoadSave && flow.player().package().name == "PC_LoadSave.fng" &&
              label(&flow.player(), "title") == 0x40e8a107 && focused(flow.player()) == "Save_01" &&
              row(flow, "GameID_08") == "------------" && row(flow, "GameDate_01") == "------------",
          "eight empty rows");
    for (int i = 0; i < 125; ++i) flow.update(20);  // the package fades its parts in one after another
    for (const char* name : {"title", "GameID_01", "GameID_02", "GameDate_08"}) {
        const int o = find_named(flow.player(), name);
        check(flow.player().world(o).color[3] > 100, std::string("can be seen: ") + name);
    }
    const PackagePlayer* bar = flow.bar();
    check(bar && shown(*bar, "Back_text") && !shown(*bar, "DeleteProfile_text"), "bar with Back");

    // Free row: the name is typed in the row.
    press(flow, MenuKey::Up);
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(flow.typing() && row(flow, "GameID_02") == "|", "typing in row 2");
    type(flow, "Lap 1xx");
    press(flow, MenuKey::Back);
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::LoadSave && row(flow, "GameID_02").compare(0, 4, "Lap1") == 0,
          "backspace while typing");
    type(flow, "\x1b");
    check(!flow.typing() && row(flow, "GameID_02") == "------------" && !s.profiles.slot_used(1),
          "Escape saves nothing");
    press(flow, MenuKey::Accept);
    type(flow, "Start\r");
    check(!flow.dialog() && row(flow, "GameID_02") == "Start" && row(flow, "GameDate_02").size() == 16,
          "saved with name and date");

    // Used row: ask first.
    s.career.new_game("GOLF", 1, 0);
    press(flow, MenuKey::Accept);
    check(flow.asking() && text(*flow.dialog(), "message_blurb").find("Overwrite") == 0, "overwrite question");
    press(flow, MenuKey::Accept);
    check(!flow.dialog() && !flow.typing(), "Cancel is chosen first");
    press(flow, MenuKey::Accept);
    say_yes(flow);
    check(flow.typing(), "OK asks for a name");
    type(flow, "\x1b");
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::OptionsList, "back to the options");
    check(flow.screen() == Screen::OptionsList && text(flow.player(), "OptionNametext_1") == "Save" &&
              text(flow.player(), "OptionNametext_2") == "Load" && !shown(flow.player(), "OptionNametext_3"),
          "SAVE/LOAD: rows Save and Load, " + text(flow.player(), "OptionNametext_1"));
}

NFSU_TEST_DATA(load_save_screen_loads) {
    const TempFolder dir("nfsu_test_fe_load");
    Session s(game_dir, dir);
    FrontEndFlow& flow = s.flow;
    open_save_games(s);
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    type(flow, "Start\r");
    s.career.new_game("GOLF", 1, 0);
    press(flow, MenuKey::Back);

    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(label(&flow.player(), "title") == 0xaa3f09d8, "title Load Game");
    press(flow, MenuKey::Accept);
    check(!flow.dialog() && !flow.typing(), "an empty row does nothing");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(flow.asking() && s.career.car() == "GOLF", "loading asks first");
    say_yes(flow);
    check(flow.screen() == Screen::LoadSave && !flow.dialog() && s.career.car() == "MIATA", "loaded");
    Career again = load_career(game_dir);
    check(again.load(dir.read("profile-Max.txt")) && again.car() == "MIATA", "and it is the running state now");

    dir.write("profile-Max-save-2.txt", "broken");
    press(flow, MenuKey::Accept);
    say_yes(flow);
    check(flow.asking() && label(flow.dialog(), "button1") == 0x039df715 && s.career.car() == "MIATA",
          "Load Failed offers Retry");
    press(flow, MenuKey::Accept);
    check(!flow.dialog(), "Cancel closes");
}

// SAVE in the Underground menu opens the same page.
NFSU_TEST_DATA(load_save_from_underground) {
    const TempFolder dir("nfsu_test_fe_hub");
    Session s(game_dir, dir);
    FrontEndFlow& flow = s.flow;
    open_save_games(s);
    flow.open_underground_menu();
    press(flow, MenuKey::Accept);  // a magazine, if one waits
    flow.open_underground_menu();
    check(flow.screen() == Screen::UgMenu, "Underground menu");
    for (int i = 0; i < 6 && focused(flow.player()) != "SAVE"; ++i) press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::LoadSave && flow.load_save().saving(), "SAVE in the Underground menu");
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::UgMenu, "and back");
}

NFSU_TEST_DATA(trailers_screen) {
    const TempFolder movies("nfsu_test_trailers");
    OptionsScreens options;
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.open_trailers();
    const PackagePlayer& page = flow.player();
    PackagePlayer player(page.package());
    options.open_trailers();
    options.find_trailers(movies.path());
    options.setup(Screen::Options, player, flow.language());
    options.press(Screen::Options, MenuKey::Accept, player, flow.language());
    check(options.take_dialog() == kFeatureDisabledText, "no trailer in the copy: disabled");

    movies.write("intSSX.mad", "x");
    options.find_trailers(movies.path());
    check(options.press(Screen::Options, MenuKey::Accept, player, flow.language()) == Screen::OptionsList,
          "with a trailer the list opens");
    options.setup(Screen::OptionsList, player, flow.language());
    check(text(player, "OptionNametext_1") == "SSX 3" && !shown(player, "OptionNametext_2") &&
              label(&player, "MenuTitle") == 0x4853c106,
          "one row: " + text(player, "OptionNametext_1"));
    options.press(Screen::OptionsList, MenuKey::Accept, player, flow.language());
    check(options.take_trailer() == std::string("intSSX") && !options.take_trailer(), "plays the file once");
    movies.write("NASCAR.mad", "x");
    options.find_trailers(movies.path());
    PackagePlayer both(page.package());  // freshly loaded, as FrontEndFlow does for every page
    options.setup(Screen::OptionsList, both, flow.language());
    check(text(both, "OptionNametext_1").compare(0, 14, "NASCAR Thunder") == 0 && shown(both, "OptionNametext_2"),
          "both files: " + text(both, "OptionNametext_1") + " / " + text(both, "OptionNametext_2"));
    check(options.press(Screen::OptionsList, MenuKey::Back, both, flow.language()) == Screen::Options, "back");
}
