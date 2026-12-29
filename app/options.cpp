#include "options.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

#include "core/background.h"
#include "core/file.h"
#include "game/race_simulation.h"

namespace nfsu::app {

namespace {

// "1,2,3" als Zahlen.
std::vector<int> int_list(const std::string& list) {
    std::vector<int> out;
    for (size_t start = 0; start < list.size();) {
        out.push_back(std::atoi(list.c_str() + start));
        const size_t comma = list.find(',', start);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return out;
}

// "100,2": 100 ms for one way and 2 % lost.
void read_net_line(const std::string& text, Options& o) {
    const size_t comma = text.find(',');
    o.net_delay_ms = std::atof(text.c_str());
    o.net_loss_percent = comma == std::string::npos ? 0 : std::atof(text.c_str() + comma + 1);
    const auto within = [](double value, double most) { return value >= 0 && value <= most; };
    if (!within(o.net_delay_ms, 1000) || !within(o.net_loss_percent, 50))
        throw std::runtime_error("-net-line takes 0..1000 ms and 0..50 percent\n" + std::string(usage()));
}

void check_net_options(const Options& o) {
    if (o.net_host == 0 && o.net_join.empty()) return;
    if (o.net_host != 0 && !o.net_join.empty())
        throw std::runtime_error("-net-host and -net-join exclude each other\n" + std::string(usage()));
    if (o.net_host != 0 && (o.net_host < 2 || o.net_host > 4))
        throw std::runtime_error("-net-host takes 2..4 players\n" + std::string(usage()));
    if (o.net_port < 0 || o.net_port > 65535)
        throw std::runtime_error("-net-port takes 1..65535\n" + std::string(usage()));
    if (o.event == "freerun") throw std::runtime_error("-event freerun has no net race\n" + std::string(usage()));
    // Every game has to run as fast as the others.
    if (o.fixed_dt > 0 || o.turbo || o.time_scale != 1 || o.autopilot || o.event_id >= 0)
        throw std::runtime_error(
            "-net-host and -net-join exclude -fixed-dt, -turbo, -speed, -autopilot and -event-id\n" +
            std::string(usage()));
}

}  // namespace

const char* usage() {
    return "nfsu.exe [-data <game folder>] [-mode menu|race|track|car] [-track 1001] [-car RX7] [-car2 SKYLINE]\n"
           "          [-paint GLOSS_L1_COLOR03] [-rim BBS_STYLE01_17_23] [-laps 2] [-tune 0..3] [-opponents 3] "
           "[-reverse]\n"
           "          [-event circuit|sprint|knockout|freerun|drag|drift] [-difficulty 0..2] [-traffic 0..3]\n"
           "          [-street-props original|return|off] [-start-scene on|off]\n"
           "          [-autodrive] [-mute] [-background] [-debug] [-walls] [-cam x,y,z,yaw,pitch] [-keys "
           "accept,wait,mouse:X:Y,click:X:Y]\n"
           "          [-quit <s>] [-shot <file.bmp> [-shot-at <s>]] [-fixed-dt <s>]\n"
           "          [-window windowed|borderless|exclusive] [-res 1280x960] [-integer 0|1] [-borders blur|black]\n"
           "          [-renderer auto|d3d9|opengl] [-look original|enhanced] [-reflections screen|original]\n"
           "          [-gamma original|console]\n"
           "          [-skipintro | -intro] [-movie <name>] [-language auto|English|German|...]\n"
           "          [-music-folder <folder with MP3s>]\n"
           "          [-career <savegame.txt> | -profiles <folder>] [-speed <factor>] [-turbo] [-event-id <n>]\n"
           "          [-overcar <power>[,<grip>]] [-autopilot [-autopilot-from <n>] [-autopilot-to <n>] | -showcase "
           "[-showcase-window x,y,w,h]\n"
           "          [-showcase-speed <n>] [-showcase-sound] [-showcase-hold] [-showcase-nomusic] | -showcase-record "
           "<video.mp4>]\n"
           "          [-net-host <players> | -net-join <ip[:port]>] [-net-port <n>] [-net-name <name>] "
           "[-net-line <ms>,<percent lost>]\n"
           "          [-lobby <host[:port]>|none] [-match-report on|off]";
}

Settings effective_settings(const Options& opt, const std::string& ini_path) {
    Settings s;
    // Zuschauen: nfsu.ini weder lesen noch schreiben, nie Vollbild.
    if (opt.background || opt.showcase) {
        s.display.width = 1024;
        s.display.height = 768;
        s.display.integer_scale = false;
        s.lobby = kNoLobby;  // hidden runs only ask a server they are told to
    } else {
        load_settings(ini_path, s);
    }
    WindowMode m;
    if (!opt.showcase && !opt.window.empty() && parse_window_mode(opt.window, m)) {
        s.display.mode = m;
        if (m != WindowMode::Windowed) s.display.fullscreen = m;
    }
    if (opt.res_width > 0 && opt.res_height > 0) {
        s.display.width = opt.res_width;
        s.display.height = opt.res_height;
    }
    if (opt.integer_scale >= 0) s.display.integer_scale = opt.integer_scale != 0;
    if (!opt.borders.empty()) s.display.blur_borders = opt.borders == "blur";
    if (const auto renderer = render::parse_backend(opt.renderer)) s.display.renderer = *renderer;
    if (const auto look = render::parse_look(opt.look)) s.display.look = *look;
    if (const auto reflections = render::parse_reflections(opt.reflections)) s.display.reflections = *reflections;
    if (const auto gamma = render::parse_gamma(opt.gamma)) s.display.gamma = *gamma;
    if (opt.skip_intro >= 0) s.skip_intro = opt.skip_intro != 0;
    if (!opt.lobby.empty()) s.lobby = opt.lobby;
    s.match_report = opt.match_report.value_or(s.match_report);
    if (!opt.music_folder.empty()) s.music_folder = opt.music_folder;
    if (!opt.language.empty()) s.language = opt.language;
    return s;
}

Options parse_options(int argc, char** argv) {
    Options o;
    o.data_dir = program_directory();
    for (int i = 1; i < argc; ++i) {
        // "--walls" gilt wie "-walls" (beide Schreibweisen sind üblich).
        std::string a = argv[i];
        if (a.size() > 2 && a[0] == '-' && a[1] == '-') a.erase(0, 1);
        auto value = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error(a + " needs a value\n" + usage());
            return argv[++i];
        };
        if (a == "-data")
            o.data_dir = value();
        else if (a == "-mode")
            o.mode = value();
        else if (a == "-track")
            o.track = value();
        else if (a == "-car")
            o.car = value();
        else if (a == "-car2")
            o.car2 = value();
        else if (a == "-paint")
            o.paint = value();
        else if (a == "-rim")
            o.rim = value();
        else if (a == "-laps")
            o.laps = std::atoi(value().c_str());
        else if (a == "-opponents")
            o.opponents = std::atoi(value().c_str());
        else if (a == "-reverse")
            o.reverse = true;
        else if (a == "-autodrive")
            o.autodrive = true;
        else if (a == "-tune")
            o.tune = std::atoi(value().c_str());
        else if (a == "-event")
            o.event = value();
        else if (a == "-difficulty")
            o.difficulty = std::atoi(value().c_str());
        else if (a == "-street-props") {
            o.street_props = parse_street_props(value());
            if (!o.street_props)
                throw std::runtime_error("-street-props takes original, return or off\n" + std::string(usage()));
        } else if (a == "-start-scene") {
            const std::string scene = value();
            if (scene != "on" && scene != "off")
                throw std::runtime_error("-start-scene takes on or off\n" + std::string(usage()));
            o.start_scene = scene == "on";
        } else if (a == "-traffic") {
            const std::string level = value();
            if (level.size() != 1 || level[0] < '0' || level[0] > '3')
                throw std::runtime_error("-traffic takes 0..3\n" + std::string(usage()));
            o.traffic = level[0] - '0';
        } else if (a == "-language") {
            const std::string name = value();
            const GameLanguage* found = find_language(name);
            if (!found && name != "auto")
                throw std::runtime_error("-language takes auto or a language of the game\n" + std::string(usage()));
            o.language = found ? found->name : "auto";
        } else if (a == "-music-folder")
            o.music_folder = utf8_argument(value());
        else if (a == "-mute")
            o.mute = true;
        else if (a == "-background")
            o.background = true;
        else if (a == "-debug")
            o.debug = true;
        else if (a == "-autopilot")
            o.autopilot = true;
        else if (a == "-autopilot-from")
            o.autopilot_from = std::atoi(value().c_str());
        else if (a == "-autopilot-to")
            o.autopilot_to = std::atoi(value().c_str());
        else if (a == "-showcase")
            o.showcase = true;
        else if (a == "-showcase-window")
            o.showcase_window = int_list(value());
        else if (a == "-showcase-speed")
            o.showcase_speed = float(std::atof(value().c_str()));
        else if (a == "-showcase-sound")
            o.showcase_sound = true;
        else if (a == "-showcase-hold")
            o.showcase_hold = true;
        else if (a == "-showcase-nomusic")
            o.showcase_nomusic = true;
        else if (a == "-showcase-record")
            o.record_path = value();
        else if (a == "-overcar") {
            const std::string v = value();
            const size_t comma = v.find(',');
            o.over_power = float(std::atof(v.c_str()));
            o.over_grip = comma == std::string::npos ? o.over_power : float(std::atof(v.c_str() + comma + 1));
            if (!(o.over_power >= 1 && o.over_power <= 3 && o.over_grip >= 1 && o.over_grip <= 3))
                throw std::runtime_error("-overcar takes factors from 1 to 3\n" + std::string(usage()));
            o.over_car_given = true;
        } else if (a == "-speed")
            o.time_scale = float(std::atof(value().c_str()));
        else if (a == "-turbo")
            o.turbo = true;
        else if (a == "-walls")
            o.walls = true;
        else if (a == "-cam") {
            const std::string list = value();
            size_t start = 0;
            while (start < list.size()) {
                o.cam.push_back(float(std::atof(list.c_str() + start)));
                const size_t comma = list.find(',', start);
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
            if (o.cam.size() != 5) throw std::runtime_error("-cam needs x,y,z,yaw,pitch\n" + std::string(usage()));
        } else if (a == "-quit")
            o.quit_after = std::atof(value().c_str());
        else if (a == "-shot")
            o.shot_path = value();
        else if (a == "-shot-at")
            o.shot_at = std::atof(value().c_str());
        else if (a == "-fixed-dt")
            o.fixed_dt = std::atof(value().c_str());
        else if (a == "-window")
            o.window = value();
        else if (a == "-res") {
            const std::string r = value();
            const size_t x = r.find_first_of("xX");
            o.res_width = std::atoi(r.c_str());
            o.res_height = x == std::string::npos ? 0 : std::atoi(r.c_str() + x + 1);
            if (o.res_width < 320 || o.res_height < 240)
                throw std::runtime_error("-res needs WxH, e.g. 1280x960\n" + std::string(usage()));
        } else if (a == "-integer")
            o.integer_scale = std::atoi(value().c_str()) != 0 ? 1 : 0;
        else if (a == "-borders")
            o.borders = value();
        else if (a == "-renderer")
            o.renderer = value();
        else if (a == "-look")
            o.look = value();
        else if (a == "-reflections")
            o.reflections = value();
        else if (a == "-gamma")
            o.gamma = value();
        else if (a == "-skipintro")
            o.skip_intro = 1;
        else if (a == "-intro")
            o.skip_intro = 0;  // Filme wie im Original (Orakel- und Vergleichsläufe)
        else if (a == "-movie")
            o.movie = value();
        else if (a == "-career")
            o.career_file = value();
        else if (a == "-profiles")
            o.profile_dir = value();
        else if (a == "-net-host")
            o.net_host = std::atoi(value().c_str());
        else if (a == "-net-join")
            o.net_join = value();
        else if (a == "-net-port")
            o.net_port = std::atoi(value().c_str());
        else if (a == "-net-name")
            o.net_name = value();
        else if (a == "-lobby") {
            o.lobby = value();
            if (!is_lobby_setting(o.lobby))
                throw std::runtime_error("-lobby takes a server like example.org:26191 or none\n" +
                                         std::string(usage()));
        } else if (a == "-match-report") {
            const std::string report = value();
            if (report != "on" && report != "off")
                throw std::runtime_error("-match-report takes on or off\n" + std::string(usage()));
            o.match_report = report == "on";
        } else if (a == "-net-line")
            read_net_line(value(), o);
        else if (a == "-event-id")
            o.event_id = std::atoi(value().c_str());
        else if (a == "-keys") {
            const std::string list = value();
            size_t start = 0;
            while (start <= list.size()) {
                const size_t comma = list.find(',', start);
                const std::string k =
                    list.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
                if (!k.empty()) o.keys.push_back(k);
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
        } else {
            throw std::runtime_error("Unknown option " + a + "\n" + usage());
        }
    }
    if (!o.mode.empty() && o.mode != "menu" && o.mode != "race" && o.mode != "track" && o.mode != "car")
        throw std::runtime_error("Unknown mode " + o.mode + "\n" + usage());
    if (!o.window.empty() && o.window != "windowed" && o.window != "borderless" && o.window != "exclusive")
        throw std::runtime_error("Unknown window mode " + o.window + "\n" + usage());
    if (!o.borders.empty() && o.borders != "blur" && o.borders != "black")
        throw std::runtime_error("-borders takes blur or black\n" + std::string(usage()));
    if (!o.renderer.empty() && !render::parse_backend(o.renderer))
        throw std::runtime_error("-renderer takes auto, d3d9 or opengl\n" + std::string(usage()));
    if (!o.look.empty() && !render::parse_look(o.look))
        throw std::runtime_error("-look takes original or enhanced\n" + std::string(usage()));
    if (!o.reflections.empty() && !render::parse_reflections(o.reflections))
        throw std::runtime_error("-reflections takes screen or original\n" + std::string(usage()));
    if (!o.gamma.empty() && !render::parse_gamma(o.gamma))
        throw std::runtime_error("-gamma takes original or console\n" + std::string(usage()));
    if (o.event_id < -1 || o.event_id > 255)
        throw std::runtime_error("-event-id takes 0..255\n" + std::string(usage()));
    if (!o.profile_dir.empty() && !o.career_file.empty())
        throw std::runtime_error("-career and -profiles exclude each other\n" + std::string(usage()));
    // Ohne -career ginge das Ergebnis in den echten Spielstand neben der exe.
    if (o.event_id >= 0 && o.career_file.empty())
        throw std::runtime_error("-event-id needs -career <savegame.txt>\n" + std::string(usage()));
    if (!o.record_path.empty()) {
        if (o.showcase || o.turbo || o.mute)
            throw std::runtime_error("-showcase-record excludes -showcase, -turbo and -mute\n" + std::string(usage()));
        o.autopilot = true;
        o.integer_scale = 0;    // 2x ließe bei 1920x1080 ringsum Rand, so ist die Oberfläche 1440x1080
        o.fixed_dt = 1.0 / 60;  // ein Bild je Schritt, derselbe Schritt wie im Prüflauf mit -turbo
    }
    if (o.showcase) o.autopilot = true;
    if (o.autopilot_from < 0 || o.autopilot_from > 255 || o.autopilot_to < 0 || o.autopilot_to > 255)
        throw std::runtime_error("-autopilot-from and -autopilot-to take 0..255\n" + std::string(usage()));
    if ((o.autopilot_from || o.autopilot_to) && !o.autopilot)
        throw std::runtime_error("-autopilot-from and -autopilot-to need -autopilot\n" + std::string(usage()));
    if (o.autopilot) {
        // Der Autopilot beginnt beim Programmstart und geht den Weg eines Spielers, mit eigenen Profilen.
        if (o.event_id >= 0 || !o.career_file.empty() || !o.mode.empty() || !o.keys.empty() || o.autodrive)
            throw std::runtime_error("-autopilot excludes -mode, -keys, -autodrive, -career and -event-id\n" +
                                     std::string(usage()));
        if (o.profile_dir.empty()) o.profile_dir = path_join(program_directory(), "nfsu-autopilot");
        if (!o.over_car_given) o.over_power = kAutopilotCar.power, o.over_grip = kAutopilotCar.grip;
    }
    if (!o.showcase_window.empty() &&
        (o.showcase_window.size() != 4 || o.showcase_window[2] < 320 || o.showcase_window[3] < 240))
        throw std::runtime_error("-showcase-window needs x,y,width,height\n" + std::string(usage()));
    if (o.showcase) {
        o.showcase_speed = (std::min)(20.0f, (std::max)(0.5f, o.showcase_speed));
        if (!o.showcase_sound) o.mute = true;
    } else if (o.autopilot) {
        set_background_mode();
    }
    // Unbeaufsichtigte Läufe immer im Hintergrund; die Variable erben auch Kindprozesse.
    if (o.background || o.turbo || !o.shot_path.empty() || o.quit_after > 0) set_background_mode();
    if (o.turbo && o.fixed_dt <= 0) o.fixed_dt = 1.0 / 60;  // Schritt wie ein flüssiges Spiel, nur ohne Warten
    o.background = background_mode();
    if (o.time_scale < 0.1f) o.time_scale = 0.1f;
    if (o.time_scale > 20) o.time_scale = 20;
    if (o.laps < 1) o.laps = 1;
    if (o.opponents < 0) o.opponents = 0;
    if (o.opponents > 3) o.opponents = 3;
    if (o.tune < 0 || o.tune > 3) o.tune = 0;
    if (o.difficulty < 0 || o.difficulty > 2) o.difficulty = 1;
    if (o.event != "circuit" && o.event != "sprint" && o.event != "knockout" && o.event != "freerun" &&
        o.event != "drag" && o.event != "drift")
        throw std::runtime_error("Unknown event type " + o.event + "\n" + usage());
    check_net_options(o);
    return o;
}

}  // namespace nfsu::app
