// What re-nfsu adds to the launcher of anvil (launcher/nfsu_launcher.h): every switch and every ini key of the engine
// has a control, the engine reads the built command line and nfsu.ini back, launcher.ini keeps what it should.
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#include <algorithm>
#include <cstdlib>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "../app/options.h"
#include "check.h"
#include "config/bindings.h"
#include "config/settings.h"
#include "core/background.h"
#include "core/file.h"
#include "game_copy.h"
#include "nfsu_launcher.h"
#include "re/launcher/command.h"
#include "temp_folder.h"

namespace nfsu::test {
namespace {

namespace launcher = nfsu::launcher;
using re::launcher::Control;
using re::launcher::Kind;

// The launcher as an unattended run starts it: reads and writes ini files only in a folder named with -config.
struct Started {
    launcher::View view{launcher::theme()};
    launcher::Launcher app{launcher::info(), view};

    explicit Started(const std::string& dir = "C:\\nothing here", std::vector<std::string> args = {}) {
        args.insert(args.begin(), "-background");
        app.start(dir, args);
    }
    void set(const std::string& id, const std::string& value) { check(app.model.set(id, value), "control " + id); }
    std::string command_line() { return re::launcher::join_command_line(app.arguments()); }
    bool accepts(const std::string& id, const std::string& value) {
        set(id, value);
        const bool ok = app.model.problem(*app.model.find(id)).empty();
        set(id, app.model.find(id)->initial);
        return ok;
    }
};

// Splits like the C runtime of the engine.
std::vector<std::string> split_command_line(const std::string& line) {
    std::vector<std::string> parts;
#ifdef _WIN32
    const std::wstring wide(line.begin(), line.end());  // test values are ASCII
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(wide.c_str(), &argc);
    for (int i = 0; i < argc; ++i) {
        std::string& part = parts.emplace_back();
        for (const wchar_t* c = argv[i]; *c; ++c) part += static_cast<char>(*c);  // ASCII, v143 warns else (C4244)
    }
    // NOLINTNEXTLINE(bugprone-multi-level-implicit-pointer-conversion): LocalFree takes the array as HLOCAL
    LocalFree(argv);
#else
    // The same rules by hand: 2n backslashes before a quote are n and the quote counts, 2n + 1 are n and a plain quote.
    bool quoted = false, open = false;
    for (size_t i = 0; i < line.size(); ++i) {
        if (!quoted && line[i] == ' ') {
            open = false;
            continue;
        }
        if (!open) parts.emplace_back(), open = true;
        size_t slashes = 0;
        while (i < line.size() && line[i] == '\\') ++slashes, ++i;
        const bool quote = i < line.size() && line[i] == '"';
        parts.back().append(quote ? slashes / 2 : slashes, '\\');
        if (quote && slashes % 2 == 0)
            quoted = !quoted;
        else if (quote)
            parts.back() += '"';
        else if (slashes > 0)
            --i;  // the character after the backslashes is looked at next
        else
            parts.back() += line[i];
    }
#endif
    return parts;
}

// Reads with the parser of the engine.
nfsu::app::Options parse_command_line(const std::string& arguments) {
    std::vector<std::string> parts = split_command_line("nfsu.exe " + arguments);
    parts.erase(parts.begin());
    // -background, -shot and -quit turn the background mode of this process on: put it back.
    const bool was_background = background_mode();
    const nfsu::app::Options options = nfsu::app::parse_options(parts);
    if (!was_background) {
#ifdef _WIN32
        SetEnvironmentVariableA("NFSU_BACKGROUND", nullptr);
        _putenv_s("NFSU_BACKGROUND", "");
#else
        unsetenv("NFSU_BACKGROUND");
#endif
    }
    return options;
}

bool refused(const std::string& arguments) {
    try {
        parse_command_line(arguments);
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

bool one_time(const std::string& name) {
    const std::vector<const char*>& names = launcher::one_time_switches();
    return std::any_of(names.begin(), names.end(), [&](const char* s) { return name == s; });
}

}  // namespace

NFSU_TEST(launcher_covers_every_switch_and_ini_key) {
    // The switches are in app/options.cpp, its source lies beside this test when it is built.
    std::string source = __FILE__;
    source = source.substr(0, source.find_last_of("\\/"));
    source = source.substr(0, source.find_last_of("\\/")) + "/app/options.cpp";
    const std::string code = read_text_file(source).value_or(std::string());
    const std::regex pattern("a == \"(-[a-z][a-z0-9-]*)\"");
    std::vector<std::string> switches;
    for (std::sregex_iterator it(code.begin(), code.end(), pattern), end; it != end; ++it) switches.push_back((*it)[1]);
    check(switches.size() >= 30, "switches found in app/options.cpp: " + std::to_string(switches.size()));

    Started s;
    std::string uncovered;
    for (const std::string& name : s.app.model.uncovered_switches(switches)) uncovered += " " + name;
    check(uncovered.empty(), "every switch has a control in the launcher" + uncovered);
    for (const Control& c : s.app.model.controls())
        if (c.has_arg)
            check(std::find(switches.begin(), switches.end(), c.arg.name) != switches.end(),
                  "the engine knows the switch of " + c.id);
    for (const char* key : graphics_keys()) {
        const Control* control = s.app.model.find(key);
        check(control && control->page == "picture", std::string(key) + " is on the Picture page");
    }

    std::istringstream ini(format_settings(Settings{}));
    std::string line;
    std::vector<std::pair<std::string, std::string>> keys;
    while (std::getline(ini, line)) {
        const size_t eq = line.find(" = ");
        if (!line.empty() && line[0] != '#' && eq != std::string::npos) keys.emplace_back("", line.substr(0, eq));
    }
    check(keys.size() > 30, "keys of nfsu.ini: " + std::to_string(keys.size()));
    for (const std::string& key : s.app.model.uncovered_keys("game", keys)) check(false, "no control for " + key);
}

NFSU_TEST(launcher_command_line_reaches_the_engine) {
    const std::string data = "C:\\Spiele\\NFS Underground\\";  // a backslash before the closing quote
    Started s;
    s.set("game_dir", "D:\\x");
    check(s.command_line() == "-data D:\\x", "without switches only -data: " + s.command_line());

    s.set("game_dir", data);
    const std::pair<const char*, const char*> values[] = {{"-mode", "race"},
                                                          {"-track", "1102"},
                                                          {"-car", "SKYLINE"},
                                                          {"-car2", "PEUGOT"},
                                                          {"-paint", "GLOSS_L1_COLOR03"},
                                                          {"-rim", "BBS_STYLE01_17_23"},
                                                          {"-event", "drift"},
                                                          {"-laps", "4"},
                                                          {"-opponents", "1"},
                                                          {"-difficulty", "2"},
                                                          {"-tune", "3"},
                                                          {"-traffic", "2"},
                                                          {"-reverse", "1"},
                                                          {"-autodrive", "1"},
                                                          {"-mute", "1"},
                                                          {"-debug", "1"},
                                                          {"-walls", "1"},
                                                          {"-background", "1"},
                                                          {"-speed", "2,5"},  // German comma
                                                          {"-cam", "1,-2,3.5,90,-10"},
                                                          {"-keys", "up,accept,back"},
                                                          {"-career", "C:\\With space\\save.txt"},
                                                          {"-shot", "a b.bmp"},
                                                          {"-shot-at", "7"},
                                                          {"-quit", "12.5"},
                                                          {"-fixed-dt", "0.02"},
                                                          {"-turbo", "1"},
                                                          {"-movie", "THX_logo"},
                                                          {"-event-id", "6"},
                                                          {"-overcar", "1.5,2"},
                                                          {"-net-port", "4000"},
                                                          {"-net-name", "Night Rider"},
                                                          {"-net-line", "100,2"}};
    for (const auto& v : values) s.set(v.first, v.second);
    for (const re::launcher::Problem& p : s.app.problems(false)) check(false, p.text);
    const nfsu::app::Options o = parse_command_line(s.command_line());
    check(o.data_dir == data, "-data with spaces and a backslash at the end: " + o.data_dir);
    check(o.mode == "race" && o.track == "1102" && o.car == "SKYLINE" && o.car2 == "PEUGOT", "mode, track, car");
    check(o.paint == "GLOSS_L1_COLOR03" && o.rim == "BBS_STYLE01_17_23" && o.event == "drift", "paint, rim, event");
    check(o.laps == 4 && o.opponents == 1 && o.difficulty == 2 && o.tune == 3, "laps, opponents, level, tuning");
    check(o.traffic == 2, "-traffic");
    check(o.reverse && o.autodrive && o.mute && o.debug && o.walls && o.background, "all check boxes");
    check(o.over_power == 1.5f && o.over_grip == 2.0f && !o.autopilot, "-overcar");
    check(o.time_scale == 2.5f, "-speed 2,5 arrives as 2.5");
    check(o.turbo && o.movie == "THX_logo", "-turbo and -movie");
    check(o.event_id == 6, "-event-id");
    check(o.net_port == 4000 && o.net_name == "Night Rider" && o.net_delay_ms == 100 && o.net_loss_percent == 2,
          "-net-port, -net-name, -net-line");
    check(o.cam.size() == 5 && o.cam[2] == 3.5f && o.cam[4] == -10.0f, "-cam");
    check(o.keys.size() == 3 && o.keys[1] == "accept", "-keys");
    check(o.career_file == "C:\\With space\\save.txt" && o.shot_path == "a b.bmp", "paths with spaces");
    check(o.shot_at == 7 && o.quit_after == 12.5 && o.fixed_dt == 0.02, "times");
    check(o.window.empty() && o.res_width == 0 && o.integer_scale == -1 && o.skip_intro == -1,
          "without the check box the picture stays in nfsu.ini");

    Started show;
    for (const auto& v : {std::pair<const char*, const char*>{"-showcase", "1"},
                          {"-showcase-window", "10,20,800,600"},
                          {"-showcase-speed", "4"},
                          {"-showcase-sound", "1"},
                          {"-showcase-hold", "1"}})
        show.set(v.first, v.second);
    const nfsu::app::Options tile = parse_command_line(show.command_line());
    check(tile.showcase && tile.autopilot && tile.showcase_speed == 4 && tile.showcase_sound && !tile.mute &&
              tile.showcase_hold && tile.showcase_window == std::vector<int>({10, 20, 800, 600}),
          "-showcase with tile, speed, sound and open window");

    Started record;
    record.set("-showcase-record", "v.mp4");
    const nfsu::app::Options video = parse_command_line(record.command_line());
    check(video.record_path == "v.mp4" && video.autopilot && !video.mute && video.fixed_dt == 1.0 / 60 &&
              video.integer_scale == 0 && !video.showcase_nomusic,
          "-showcase-record: autopilot with fixed step, sound on");
    record.set("-showcase-nomusic", "1");
    check(parse_command_line(record.command_line()).showcase_nomusic, "-showcase-nomusic on request");
    record.set("-turbo", "1");
    check(refused(record.command_line()), "-showcase-record with -turbo is refused");

    Started pilot;
    pilot.set("-autopilot", "1");
    const nfsu::app::Options a = parse_command_line(pilot.command_line());
    check(a.autopilot && !a.showcase && a.background && !a.profile_dir.empty() && a.over_power == 1 &&
              a.over_grip == 1 && a.autopilot_from == 0 && a.autopilot_to == 0,
          "-autopilot: background, own profiles, no over-car");
    pilot.set("-overcar", "3,2.2");
    const nfsu::app::Options strong = parse_command_line(pilot.command_line());
    check(strong.autopilot && strong.over_power == 3.0f && strong.over_grip == 2.2f, "-autopilot with -overcar");
    pilot.set("-autopilot-from", "23");
    pilot.set("-autopilot-to", "30");
    const nfsu::app::Options part = parse_command_line(pilot.command_line());
    check(part.autopilot_from == 23 && part.autopilot_to == 30, "-autopilot-from and -autopilot-to");
    pilot.set("-career", "a.txt");
    check(refused(pilot.command_line()), "-autopilot with -career is refused");

    Started profiles;
    profiles.set("-profiles", "C:\\With space\\p");
    check(parse_command_line(profiles.command_line()).profile_dir == "C:\\With space\\p", "-profiles");
}

NFSU_TEST(launcher_passes_display_and_intro_on_request) {
    Started s;
    s.set("game_dir", "D:\\x");
    s.set("window", "borderless");
    s.set("size", "1600x900");
    s.set("integer", "0");
    s.set("vsync", "0");
    s.set("borders", "black");
    const render::BuiltBackends built = render::built_backends();
    if (built.count > 1) s.set("renderer", "opengl");
    s.set("look", "enhanced");
    s.set("reflections", "original");
    s.set("gamma", "console");
    s.set("skip_intro", "0");
    check(s.command_line() == "-data D:\\x", "kept in nfsu.ini: " + s.command_line());
    s.set("display_as_switches", "1");
    const nfsu::app::Options d = parse_command_line(s.command_line());
    check(d.window == "borderless" && d.res_width == 1600 && d.res_height == 900 && d.integer_scale == 0 &&
              d.borders == "black" && (built.count > 1 ? d.renderer == "opengl" : d.renderer.empty()) &&
              d.look == "enhanced" && d.reflections == "original" && d.gamma == "console" && d.skip_intro == 0 &&
              d.traffic == -1,
          "picture and intro as switches: " + s.command_line());
    if (built.count <= 1) {
        const Control* renderer = s.app.model.find("renderer");
        check(renderer && !s.app.model.disabled_reason(*renderer).empty() &&
                  renderer->value == render::backend_name(built.data[0]),
              "single built renderer is shown disabled with its value");
        check(s.app.model.value("renderer") == render::backend_name(built.data[0]),
              "renderer shows the concrete built value, not auto");
    }
    check(s.command_line().find("-vsync") == std::string::npos, "VSync stays in nfsu.ini");
    s.set("skip_intro", "1");
    s.set("size", "0x0");
    s.set("traffic", "0");  // "off"
    const nfsu::app::Options d2 = parse_command_line(s.command_line());
    check(d2.skip_intro == 1 && d2.res_width == 0, "-skipintro, automatic size without -res");
    check(d2.traffic == 0, "traffic off as -traffic 0");
    s.set("-traffic", "3");
    check(parse_command_line(s.command_line()).traffic == 3, "a chosen level goes first");
}

NFSU_TEST(launcher_rejects_bad_values) {
    Started s;
    check(!s.accepts("-mode", "fly") && !s.accepts("-event", "x") && !s.accepts("-opponents", "4"), "choices");
    check(!s.accepts("-laps", "0") && !s.accepts("-laps", "2x") && !s.accepts("-track", "abc"), "whole numbers");
    check(!s.accepts("-speed", "100") && !s.accepts("-quit", "0") && !s.accepts("-fixed-dt", "-1"), "limits");
    check(!s.accepts("-cam", "1,2,3") && !s.accepts("-cam", "1,2,3,4,x") && !s.accepts("-keys", "up,jump") &&
              !s.accepts("-keys", "type:"),
          "camera and menu keys");
    check(s.accepts("-keys", "type:Max1,accept,delete,quit,escape") && s.accepts("-laps", "") &&
              s.accepts("-speed", "  ") && s.accepts("-track", "1003"),
          "empty fields and good values");
    check(!s.accepts("-autopilot-from", "256") && s.accepts("-autopilot-from", "255"), "-autopilot-from 0..255");
    check(!s.accepts("size", "100x100") && !s.accepts("size", "1280x200") && s.accepts("size", "1280x960") &&
              s.accepts("size", "0x0"),
          "window size");
}

NFSU_TEST(launcher_forgets_one_time_switches) {
    const TempFolder folder("nfsu_launcher_own");
    // As an earlier launcher wrote it, with every one-time switch set.
    std::string old = "game_dir = C:\\Games #1; old\\NFSU\ndisplay_as_switches = 1\nmode = race\nwalls = 1\nlaps = 3\n";
    for (const char* name : launcher::one_time_switches()) old += std::string(name + 1) + " = 1\n";
    folder.write("launcher.ini", old);
    Started s(folder.path(), {"-config", folder.path()});
    check(s.app.folder().find("NFSU") != std::string::npos || !s.app.folder().empty(), "game folder read");
    check(s.app.model.checked("display_as_switches") && s.app.model.value("-mode") == "race" &&
              s.app.model.checked("-walls") && s.app.model.value("-laps") == "3",
          "remembered switches of an old launcher.ini");
    for (const char* name : launcher::one_time_switches()) {
        const Control& c = *s.app.model.find(name);
        check(c.kind == Kind::Check ? !c.checked() : c.value.empty(), std::string("not read back: ") + name);
    }

    folder.write("launcher.ini", "");
    Started w(folder.path(), {"-config", folder.path()});
    for (const Control& c : w.app.model.controls())
        if (c.page == "workshop" && c.has_arg && one_time(c.id)) w.set(c.id, "1");
    w.set("-mode", "car");
    w.set("-walls", "1");
    check(w.app.save(), "saved");
    const std::string saved = "\n" + folder.read("launcher.ini");
    check(saved.find("\nmode = car") != std::string::npos && saved.find("\nwalls = 1") != std::string::npos,
          "remembered switches saved: " + saved);
    const std::string line = w.command_line() + " ";
    for (const char* name : launcher::one_time_switches()) {
        check(saved.find("\n" + std::string(name + 1) + " ") == std::string::npos, std::string("not saved: ") + name);
        check(line.find(std::string(" ") + name + " ") != std::string::npos, std::string("still passed: ") + name);
    }
}

NFSU_TEST(launcher_reads_and_keeps_nfsu_ini) {
    const TempFolder folder("nfsu_launcher_ini");
    folder.write("nfsu.ini",
                 "# my comment\nwindow = borderless # a remark\nvolume_music = 3\nfoo = bar\n"
                 "bind_throttle = W, None, Joy 1\nskip_intro = 7\nwidth = 1600\nheight = 900\n");
    Started s(folder.path(), {"-config", folder.path()});
    check(s.app.model.value("window") == "borderless" && s.app.model.value("volume_music") == "3" &&
              s.app.model.value("size") == "1600x900",
          "values as the engine reads them");
    check(s.app.model.value("skip_intro") == "1", "an invalid value is the default, as for the engine");
    check(s.app.model.value("bind_throttle") == "W" && s.app.model.value("joy_throttle") == "Joy 1", "binding");
    check(!s.app.model.dirty(), "nothing changed by reading");

    s.set("bind_throttle", "W, Up");
    s.set("transmission", "manual");
    s.set("hud_gauges", "0");
    check(s.app.save(), "saved");
    const std::string text = folder.read("nfsu.ini");
    check(text.find("# my comment") != std::string::npos && text.find("foo = bar") != std::string::npos,
          "comments and unknown keys stay: " + text);
    check(text.find("bind_throttle = W, Up, Joy 1") != std::string::npos, "keys and joystick in one key: " + text);
    Settings read;
    parse_settings(text, read);
    check(read.options.manual_transmission && !read.options.hud_gauges && read.options.volume[2] == 3 &&
              read.display.width == 1600 && read.options.bindings[GameAction::Throttle].keys[1] == VK_UP,
          "the engine reads the new file");

    s.set("joy_throttle", "None");
    check(s.app.save(), "saved again");
    check(folder.read("nfsu.ini").find("bind_throttle = W, Up, None") != std::string::npos, "joystick removed");

    check(s.app.model.value("bind2_throttle") == "W" && s.app.model.value("joy2_throttle") == "Joy Y-",
          "player 2 starts with the defaults of the engine");
    s.set("bind2_throttle", "I");
    s.set("joy2_throttle", "Joy 8");
    check(s.app.save(), "saved with keys of player 2");
    parse_settings(folder.read("nfsu.ini"), read);
    check(format_binding(read.options.second_bindings[GameAction::Throttle]) == "I, None, Joy 8" &&
              read.options.bindings[GameAction::Throttle].keys[1] == VK_UP,
          "the engine reads the keys of player 2, player 1 keeps theirs");
}

// The ini files and the command line carry the folder in UTF-8. Earlier launchers wrote launcher.ini in the code page.
NFSU_TEST(report_folder_names_launcher) {
    const TempFolder folder("nfsu_launcher_names");
    const std::string game = folder.file(kForeignName);
    // With a game in it: an empty folder loses against an installed one, such as ~/Games/nfsu.
    fill_game_copy(game);
    {
        Started s(folder.path(), {"-config", folder.path()});
        s.set("game_dir", game);
        check(s.app.save(), "saved");
        const std::string saved = folder.read("launcher.ini");
        check(saved.find("game_dir = " + game) != std::string::npos, "the folder is in launcher.ini: " + saved);
        const std::vector<std::string> arguments = s.app.arguments();
        check(std::find(arguments.begin(), arguments.end(), game) != arguments.end(), "and goes to the game");
    }
    const Started again(folder.path(), {"-config", folder.path()});
    check(again.app.model.value("game_dir") == game, "read back: " + again.app.model.value("game_dir"));
    std::filesystem::remove_all(system_path(game));

#ifdef _WIN32
    const std::string umlaut = "C:\\Spiele \xc3\xbc";
    std::string old;
    if (!re::launcher::to_ansi(umlaut, &old) || old == umlaut) return;  // the code page has no umlaut, or is UTF-8
    folder.write("launcher.ini", "mode = race\nnet-name = " + old + "\n");
    const Started earlier(folder.path(), {"-config", folder.path()});
    check(earlier.app.model.value("-net-name") == umlaut, "ANSI of an earlier launcher");
#endif
}

NFSU_TEST(launcher_binds_the_keys_of_the_engine) {
    Started s;
    for (int vk = 1; vk <= 0xfe; ++vk) {
        re::launcher::ui::KeyInput input;
        input.code = vk;
        const std::string name = s.view.key_name(input);
        if (!is_bindable_key(vk)) {
            check(name.empty(), "not bindable: " + std::to_string(vk));
            continue;
        }
        check(name == nfsu::key_name(vk) && s.accepts("bind_throttle", name), "key " + std::to_string(vk) + " " + name);
    }
}

NFSU_TEST(launcher_lets_both_players_share_a_key) {
    Started s;
    check(s.app.model.key_conflicts().empty(), "the defaults of the two players are no conflict");
    s.set("bind2_brake", "W");
    check(s.app.model.key_conflicts().size() == 1, "two actions of player 2 on one key are");
}

NFSU_TEST(launcher_theme_is_readable) {
    for (const std::string& problem : re::launcher::ui::theme_problems(launcher::theme())) check(false, problem);
    check(!launcher::theme().title.empty() && !launcher::theme().lettering.empty() &&
              !launcher::theme().spine.empty() && !launcher::theme().icon.empty(),
          "title picture, lettering, spine and icon");
}

}  // namespace nfsu::test
