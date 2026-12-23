// Logik des Launchers (launcher/launcher_logic.h): Jeder Schalter und jeder ini-Schlüssel der Engine hat ein
// Bedienelement, die gebaute Kommandozeile liest die Engine so zurück, launcher.ini übersteht den Rundlauf.
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "../app/options.h"
#include "check.h"
#include "core/background.h"
#include "launcher_logic.h"

namespace nfsu::test {
namespace {

using namespace nfsu::launcher;

// Zerlegt wie die C-Laufzeit der Engine und liest mit deren Parser.
nfsu::app::Options parse_command_line(const std::string& arguments) {
    const std::string line = "nfsu.exe " + arguments;
    const std::wstring wide(line.begin(), line.end());  // Testwerte sind ASCII
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(wide.c_str(), &argc);
    std::vector<std::string> parts;
    for (int i = 0; i < argc; ++i) {
        std::string& part = parts.emplace_back();
        for (const wchar_t* c = argv[i]; *c; ++c) part += static_cast<char>(*c);  // ASCII, v143 warnt sonst (C4244)
    }
    // NOLINTNEXTLINE(bugprone-multi-level-implicit-pointer-conversion): LocalFree nimmt das Feld als HLOCAL
    LocalFree(argv);
    std::vector<char*> pointers;
    pointers.reserve(parts.size());
    for (std::string& p : parts) pointers.push_back(&p[0]);
    // -background, -shot und -quit schalten den Hintergrundmodus des Prozesses ein: danach zurückstellen.
    const bool was_background = background_mode();
    const nfsu::app::Options options = nfsu::app::parse_options(int(pointers.size()), pointers.data());
    if (!was_background) {
        SetEnvironmentVariableA("NFSU_BACKGROUND", nullptr);
        _putenv_s("NFSU_BACKGROUND", "");
    }
    return options;
}

bool known(const std::vector<const char*>& list, const std::string& name) {
    return std::any_of(list.begin(), list.end(), [&](const char* s) { return name == s; });
}

}  // namespace

NFSU_TEST(launcher_covers_every_switch_and_ini_key) {
    // Die Schalter stehen in app/options.cpp, Quelle liegt beim Bauen neben dem Test.
    std::string source = __FILE__;
    source = source.substr(0, source.find_last_of("\\/"));
    source = source.substr(0, source.find_last_of("\\/")) + "/app/options.cpp";
    std::ifstream file(source, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    const std::string code = text.str();
    const std::regex pattern("a == \"-([a-z-]+)\"");
    size_t found = 0;
    std::string uncovered;
    for (std::sregex_iterator it(code.begin(), code.end(), pattern), end; it != end; ++it) {
        const std::string name = (*it)[1];
        ++found;
        const bool in_table = std::any_of(engine_switches().begin(), engine_switches().end(),
                                          [&](const SwitchInfo& s) { return name == s.name; });
        if (!in_table && !known(covered_switches(), name)) uncovered += " -" + name;
    }
    check(found >= 30, "Schalter in app/options.cpp gefunden: " + std::to_string(found));
    check(uncovered.empty(), "jeder Schalter hat ein Bedienelement im Launcher" + uncovered);
    check(found == engine_switches().size() + covered_switches().size(), "der Launcher kennt keinen Schalter zu viel");

    std::istringstream ini(format_settings(Settings{}));
    std::string line;
    size_t keys = 0;
    while (std::getline(ini, line)) {
        const size_t eq = line.find(" = ");
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        ++keys;
        check(known(covered_ini_keys(), line.substr(0, eq)), "ini-Schlüssel mit Bedienelement: " + line.substr(0, eq));
    }
    check(keys == covered_ini_keys().size(), "so viele ini-Schlüssel wie Bedienelemente");
}

NFSU_TEST(launcher_command_line_reaches_the_engine) {
    SwitchValues v;
    v["mode"] = "race";
    v["track"] = "1102";
    v["car"] = "SKYLINE";
    v["paint"] = "GLOSS_L1_COLOR03";
    v["rim"] = "BBS_STYLE01_17_23";
    v["event"] = "drift";
    v["laps"] = "4";
    v["opponents"] = "1";
    v["difficulty"] = "2";
    v["tune"] = "3";
    v["traffic"] = "2";
    for (const char* flag : {"reverse", "autodrive", "mute", "debug", "walls", "background"}) v[flag] = "1";
    v["speed"] = "2,5";  // deutsches Komma
    v["cam"] = "1,-2,3.5,90,-10";
    v["keys"] = "up,accept,back";
    v["career"] = "C:\\Mit Leerzeichen\\stand.txt";
    v["shot"] = "a \"b\".bmp";
    v["shot-at"] = "7";
    v["quit"] = "12.5";
    v["fixed-dt"] = "0.02";
    v["turbo"] = "1";
    v["movie"] = "THX_logo";
    v["event-id"] = "6";
    v["overcar"] = "1.5,2";
    check(check_switches(v).empty(), "alle Werte gültig: " + check_switches(v));
    // -career und -profiles schließen sich aus, der Autopilot und die Schaufenster-Schalter vertragen sich nicht mit
    // dem Direktstart: sie werden unten für sich geprüft.
    check(v.size() + 11 == engine_switches().size(), "der Test setzt jeden Schalter");
    const nfsu::app::Options show = parse_command_line(engine_arguments("D:\\x", {{"showcase", "1"},
                                                                                  {"showcase-window", "10,20,800,600"},
                                                                                  {"showcase-speed", "4"},
                                                                                  {"showcase-sound", "1"},
                                                                                  {"showcase-hold", "1"}}));
    check(show.showcase && show.autopilot && show.showcase_speed == 4 && show.showcase_sound && !show.mute &&
              show.showcase_hold && show.showcase_window == std::vector<int>({10, 20, 800, 600}),
          "-showcase mit Kachel, Tempo, Ton und offenem Fenster");
    const nfsu::app::Options video = parse_command_line(engine_arguments("D:\\x", {{"showcase-record", "v.mp4"}}));
    check(video.record_path == "v.mp4" && video.autopilot && !video.mute && video.fixed_dt == 1.0 / 60 &&
              video.integer_scale == 0,
          "-showcase-record: Autopilot mit festem Schritt, Ton an, Oberfläche in voller Höhe");
    check(parse_command_line(engine_arguments("D:\\x", {{"showcase-record", "v.mp4"}, {"showcase-nomusic", "1"}}))
                  .showcase_nomusic &&
              !video.showcase_nomusic,
          "-showcase-nomusic nur auf Wunsch");
    bool silent = false;
    try {
        parse_command_line(engine_arguments("D:\\x", {{"showcase-record", "v.mp4"}, {"turbo", "1"}}));
    } catch (const std::exception&) {
        silent = true;
    }
    check(silent, "-showcase-record und -turbo zusammen werden abgelehnt");
    const nfsu::app::Options pilot = parse_command_line(engine_arguments("D:\\x", {{"autopilot", "1"}}));
    check(pilot.autopilot && !pilot.showcase && pilot.background && !pilot.profile_dir.empty() &&
              pilot.over_power > 1 && pilot.over_grip > 1,
          "-autopilot: Hintergrund, eigene Profile, Über-Auto");
    const nfsu::app::Options part = parse_command_line(
        engine_arguments("D:\\x", {{"autopilot", "1"}, {"autopilot-from", "23"}, {"autopilot-to", "30"}}));
    check(part.autopilot_from == 23 && part.autopilot_to == 30 && pilot.autopilot_from == 0 && pilot.autopilot_to == 0,
          "-autopilot-from und -autopilot-to");
    bool lonely = false;
    try {
        parse_command_line(engine_arguments("D:\\x", {{"autopilot-to", "30"}}));
    } catch (const std::exception&) {
        lonely = true;
    }
    check(lonely, "-autopilot-to ohne -autopilot wird abgelehnt");
    check(!check_switches({{"autopilot-from", "256"}}).empty() && check_switches({{"autopilot-from", "255"}}).empty(),
          "-autopilot-from nur 0..255");
    check(parse_command_line(engine_arguments("D:\\x", {{"profiles", "C:\\Mit Leerzeichen\\p"}})).profile_dir ==
              "C:\\Mit Leerzeichen\\p",
          "-profiles");
    check(check_switches({{"keys", "type:Max1,accept,delete,quit,escape"}}).empty() &&
              !check_switches({{"keys", "type:"}}).empty(),
          "Tasten der Profilseite");
    bool both = false;
    try {
        parse_command_line(engine_arguments("D:\\x", {{"profiles", "p"}, {"career", "a.txt"}}));
    } catch (const std::exception&) {
        both = true;
    }
    check(both, "-career und -profiles zusammen werden abgelehnt");
    bool refused = false;
    try {
        parse_command_line(engine_arguments("D:\\x", {{"autopilot", "1"}, {"career", "a.txt"}}));
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "-autopilot mit -career wird abgelehnt");

    const std::string data = "C:\\Spiele\\NFS Underground\\";  // Backslash vor dem Anführungszeichen
    const nfsu::app::Options o = parse_command_line(engine_arguments(data, v));
    check(o.data_dir == data, "-data mit Leerzeichen und Backslash am Ende: " + o.data_dir);
    check(o.mode == "race" && o.track == "1102" && o.car == "SKYLINE", "Modus, Strecke, Auto");
    check(o.paint == "GLOSS_L1_COLOR03" && o.rim == "BBS_STYLE01_17_23" && o.event == "drift", "Lack, Felge, Rennart");
    check(o.laps == 4 && o.opponents == 1 && o.difficulty == 2 && o.tune == 3, "Runden, Gegner, Stufe, Tuning");
    check(o.traffic == 2, "-traffic");
    check(o.reverse && o.autodrive && o.mute && o.debug && o.walls && o.background, "alle Haken");
    check(o.over_power == 1.5f && o.over_grip == 2.0f && !o.autopilot, "-overcar");
    check(o.time_scale == 2.5f, "-speed 2,5 kommt als 2.5 an");
    check(o.turbo && o.movie == "THX_logo", "-turbo und -movie");
    check(o.event_id == 6, "-event-id");
    check(o.cam.size() == 5 && o.cam[2] == 3.5f && o.cam[4] == -10.0f, "-cam");
    check(o.keys.size() == 3 && o.keys[1] == "accept", "-keys");
    check(o.career_file == v["career"] && o.shot_path == v["shot"], "Pfade mit Leerzeichen und Anführungszeichen");
    check(o.shot_at == 7 && o.quit_after == 12.5 && o.fixed_dt == 0.02, "Zeiten");
    check(o.window.empty() && o.res_width == 0 && o.integer_scale == -1 && o.skip_intro == -1,
          "ohne den Haken bleibt die Anzeige in nfsu.ini");

    Settings display;
    display.display.mode = WindowMode::Borderless;
    display.display.width = 1600;
    display.display.height = 900;
    display.display.integer_scale = false;
    display.display.blur_borders = false;
    display.skip_intro = false;
    const nfsu::app::Options d = parse_command_line(engine_arguments("D:\\x", {}, &display));
    check(d.window == "borderless" && d.res_width == 1600 && d.res_height == 900 && d.integer_scale == 0 &&
              d.borders == "black" && d.skip_intro == 0,
          "Anzeige und Intro als Schalter");
    check(d.traffic == -1, "Verkehr wie im Original braucht keinen Schalter");
    display.skip_intro = true;
    display.display.width = 0;
    display.traffic = false;
    const nfsu::app::Options d2 = parse_command_line(engine_arguments("D:\\x", {}, &display));
    check(d2.skip_intro == 1 && d2.res_width == 0, "-skipintro, automatische Größe ohne -res");
    check(d2.traffic == 0, "abgeschalteter Verkehr als Schalter");
    check(parse_command_line(engine_arguments("D:\\x", {{"traffic", "3"}}, &display)).traffic == 3,
          "ein gesetzter -traffic geht vor");
    check(engine_arguments("D:\\x", {}) == "-data D:\\x", "ohne Schalter nur -data");
}

NFSU_TEST(launcher_rejects_bad_values) {
    auto bad = [](const char* name, const char* value) { return !check_switches({{name, value}}).empty(); };
    check(bad("mode", "fly") && bad("event", "x") && bad("opponents", "4"), "Auswahlwerte");
    check(bad("laps", "0") && bad("laps", "2x") && bad("track", "abc"), "ganze Zahlen");
    check(bad("speed", "100") && bad("quit", "0") && bad("fixed-dt", "-1"), "Grenzen");
    check(bad("cam", "1,2,3") && bad("cam", "1,2,3,4,x") && bad("keys", "up,jump"), "Kamera und Tasten");
    check(check_switches({{"laps", ""}, {"speed", "  "}}).empty(), "leere Felder zählen nicht");
    check(check_switches({{"laps", "0"}}) == "-laps: \"0\" is not valid, expected a whole number from 1 to 99.",
          "Meldung der Oberfläche ist englisch und nennt den Schalter: " + check_switches({{"laps", "0"}}));

    DisplaySettings d;
    d.width = 5;
    check(parse_window_size("", "", d) && d.width == 0 && d.height == 0, "leer = automatisch");
    check(parse_window_size("1280", "960", d) && d.width == 1280 && d.height == 960, "1280x960");
    check(!parse_window_size("1280", "", d) && !parse_window_size("100", "100", d) && d.width == 1280,
          "halbe oder zu kleine Angaben ändern nichts");
}

NFSU_TEST(launcher_config_round_trip) {
    LauncherConfig c;
    c.game_dir = "C:\\Spiele #1; alt\\NFSU";
    c.display_as_switches = true;
    c.switches = {{"mode", "race"}, {"walls", "1"}, {"laps", ""}};
    const LauncherConfig back = parse_launcher_config(format_launcher_config(c));
    check(back.game_dir == c.game_dir, "Pfad mit # und ; bleibt");
    check(back.display_as_switches && back.switches.size() == 2 && back.switches.at("mode") == "race",
          "Schalter und Haken bleiben, leere Werte nicht");
    check(parse_launcher_config("# x\nunbekannt = 1\n\n").switches.empty(), "Unbekanntes wird übergangen");
}

NFSU_TEST(launcher_forgets_one_time_switches) {
    // Every switch of the engine set: saving and loading must drop exactly these, the command line keeps them.
    // Sorted like the SwitchValues map.
    const std::vector<std::string> expected = {"autopilot",
                                               "autopilot-from",
                                               "autopilot-to",
                                               "background",
                                               "quit",
                                               "shot",
                                               "shot-at",
                                               "showcase",
                                               "showcase-hold",
                                               "showcase-nomusic",
                                               "showcase-record",
                                               "showcase-sound",
                                               "showcase-speed",
                                               "showcase-window",
                                               "turbo"};
    LauncherConfig c;
    std::string old_file;  // as an earlier launcher wrote it
    for (const SwitchInfo& s : engine_switches()) {
        c.switches[s.name] = "1";
        old_file += std::string(s.name) + " = 1\n";
    }
    auto dropped = [&](const SwitchValues& kept) {
        std::vector<std::string> names;
        for (const auto& kv : c.switches)
            if (kept.count(kv.first) == 0) names.push_back(kv.first);
        return names;
    };
    const std::string saved = format_launcher_config(c);
    SwitchValues written;
    for (const SwitchInfo& s : engine_switches())
        if (saved.find("\n" + std::string(s.name) + " = ") != std::string::npos) written[s.name] = "1";
    check(dropped(written) == expected, "saving drops exactly the one-time switches");
    check(dropped(parse_launcher_config(old_file).switches) == expected,
          "loading drops exactly the one-time switches, also from an older launcher.ini");

    const std::string line = engine_arguments("D:\\x", c.switches) + " ";
    for (const std::string& name : expected)
        check(line.find(" -" + name + " ") != std::string::npos, "still on the command line: -" + name);
}

}  // namespace nfsu::test
