#include "options.h"

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <stdexcept>

#include "core/background.h"
#include "core/file.h"
#include "game/race_simulation.h"

namespace nfsu::app {

namespace {

std::runtime_error usage_error(const std::string& text) {
    return std::runtime_error(text + "\n" + usage());
}

bool is_one_of(const std::string& value, std::initializer_list<const char*> names) {
    return std::any_of(names.begin(), names.end(), [&](const char* name) { return value == name; });
}

// The arguments after the program name, one switch after the other.
class Arguments {
public:
    explicit Arguments(const std::vector<std::string>& list) : list_(list) {}

    [[nodiscard]] bool done() const { return next_ >= list_.size(); }

    // "--walls" counts as "-walls", both spellings are common.
    std::string next_switch() {
        std::string a = list_[next_++];
        if (a.size() > 2 && a[0] == '-' && a[1] == '-') a.erase(0, 1);
        return a;
    }

    std::string value(const std::string& name) {
        if (done()) throw usage_error(name + " needs a value");
        return list_[next_++];
    }
    int number(const std::string& name) { return std::atoi(value(name).c_str()); }
    double real(const std::string& name) { return std::atof(value(name).c_str()); }

private:
    const std::vector<std::string>& list_;
    size_t next_ = 0;
};

// "1,2,3" as numbers.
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

// -cam x,y,z,yaw,pitch
void read_camera(const std::string& list, std::vector<float>& cam) {
    for (size_t start = 0; start < list.size();) {
        cam.push_back(float(std::atof(list.c_str() + start)));
        const size_t comma = list.find(',', start);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    if (cam.size() != 5) throw usage_error("-cam needs x,y,z,yaw,pitch");
}

// -keys accept,wait,...: empty names between two commas are skipped.
void read_keys(const std::string& list, std::vector<std::string>& keys) {
    size_t start = 0;
    while (start <= list.size()) {
        const size_t comma = list.find(',', start);
        const std::string k = list.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        if (!k.empty()) keys.push_back(k);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
}

// "100,2": 100 ms for one way and 2 % lost.
void read_net_line(const std::string& text, Options& o) {
    const size_t comma = text.find(',');
    o.net_delay_ms = std::atof(text.c_str());
    o.net_loss_percent = comma == std::string::npos ? 0 : std::atof(text.c_str() + comma + 1);
    const auto within = [](double value, double most) { return value >= 0 && value <= most; };
    if (!within(o.net_delay_ms, 1000) || !within(o.net_loss_percent, 50))
        throw usage_error("-net-line takes 0..1000 ms and 0..50 percent");
}

// "1.5,2": power and grip, one number sets both.
void read_overcar(const std::string& v, Options& o) {
    const size_t comma = v.find(',');
    o.over_power = float(std::atof(v.c_str()));
    o.over_grip = comma == std::string::npos ? o.over_power : float(std::atof(v.c_str() + comma + 1));
    if (!(o.over_power >= 1 && o.over_power <= 3 && o.over_grip >= 1 && o.over_grip <= 3))
        throw usage_error("-overcar takes factors from 1 to 3");
}

// "1280x960"
void read_resolution(const std::string& r, Options& o) {
    const size_t x = r.find_first_of("xX");
    o.res_width = std::atoi(r.c_str());
    o.res_height = x == std::string::npos ? 0 : std::atoi(r.c_str() + x + 1);
    if (o.res_width < 320 || o.res_height < 240) throw usage_error("-res needs WxH, e.g. 1280x960");
}

bool on_off(const std::string& name, const std::string& value) {
    if (value != "on" && value != "off") throw usage_error(name + " takes on or off");
    return value == "on";
}

int traffic_level(const std::string& level) {
    if (level.size() != 1 || level[0] < '0' || level[0] > '3') throw usage_error("-traffic takes 0..3");
    return level[0] - '0';
}

StreetPropsMode street_props_mode(const std::string& name) {
    const std::optional<StreetPropsMode> mode = parse_street_props(name);
    if (!mode) throw usage_error("-street-props takes original, return or off");
    return *mode;
}

std::string language_choice(const std::string& name) {
    const GameLanguage* found = find_language(name);
    if (!found && name != "auto") throw usage_error("-language takes auto or a language of the game");
    return found ? found->name : "auto";
}

std::string lobby_choice(const std::string& lobby) {
    if (!is_lobby_setting(lobby)) throw usage_error("-lobby takes a server like example.org:26191 or none");
    return lobby;
}

// What the race started without the menu looks like.
bool read_race_switch(const std::string& a, Arguments& args, Options& o) {
    if (a == "-mode")
        o.mode = args.value(a);
    else if (a == "-track")
        o.track = args.value(a);
    else if (a == "-car")
        o.car = args.value(a);
    else if (a == "-car2")
        o.car2 = args.value(a);
    else if (a == "-paint")
        o.paint = args.value(a);
    else if (a == "-rim")
        o.rim = args.value(a);
    else if (a == "-laps")
        o.laps = args.number(a);
    else if (a == "-opponents")
        o.opponents = args.number(a);
    else if (a == "-reverse")
        o.reverse = true;
    else if (a == "-autodrive")
        o.autodrive = true;
    else if (a == "-tune")
        o.tune = args.number(a);
    else if (a == "-event")
        o.event = args.value(a);
    else if (a == "-difficulty")
        o.difficulty = args.number(a);
    else if (a == "-street-props")
        o.street_props = street_props_mode(args.value(a));
    else if (a == "-start-scene")
        o.start_scene = on_off(a, args.value(a));
    else if (a == "-traffic")
        o.traffic = traffic_level(args.value(a));
    else if (a == "-overcar")
        read_overcar(args.value(a), o);
    else if (a == "-event-id")
        o.event_id = args.number(a);
    else
        return false;
    return true;
}

// Where the game and its saves are, how it looks and sounds.
bool read_setup_switch(const std::string& a, Arguments& args, Options& o) {
    if (a == "-data")
        o.data_dir = args.value(a);
    else if (a == "-career")
        o.career_file = args.value(a);
    else if (a == "-profiles")
        o.profile_dir = args.value(a);
    else if (a == "-language")
        o.language = language_choice(args.value(a));
    else if (a == "-music-folder")
        o.music_folder = args.value(a);
    else if (a == "-mute")
        o.mute = true;
    else if (a == "-skipintro")
        o.skip_intro = 1;
    else if (a == "-intro")
        o.skip_intro = 0;  // movies as in the original (oracle and comparison runs)
    else if (a == "-movie")
        o.movie = args.value(a);
    else if (a == "-window")
        o.window = args.value(a);
    else if (a == "-res")
        read_resolution(args.value(a), o);
    else if (a == "-integer")
        o.integer_scale = args.number(a) != 0 ? 1 : 0;
    else if (a == "-borders")
        o.borders = args.value(a);
    else if (a == "-renderer")
        o.renderer = args.value(a);
    else if (a == "-look")
        o.look = args.value(a);
    else if (a == "-reflections")
        o.reflections = args.value(a);
    else if (a == "-gamma")
        o.gamma = args.value(a);
    else
        return false;
    return true;
}

// Runs without a player: tests, pictures, the autopilot and the showcase.
bool read_run_switch(const std::string& a, Arguments& args, Options& o) {
    if (a == "-background")
        o.background = true;
    else if (a == "-debug")
        o.debug = true;
    else if (a == "-autopilot")
        o.autopilot = true;
    else if (a == "-autopilot-from")
        o.autopilot_from = args.number(a);
    else if (a == "-autopilot-to")
        o.autopilot_to = args.number(a);
    else if (a == "-showcase")
        o.showcase = true;
    else if (a == "-showcase-window")
        o.showcase_window = int_list(args.value(a));
    else if (a == "-showcase-speed")
        o.showcase_speed = float(args.real(a));
    else if (a == "-showcase-sound")
        o.showcase_sound = true;
    else if (a == "-showcase-hold")
        o.showcase_hold = true;
    else if (a == "-showcase-nomusic")
        o.showcase_nomusic = true;
    else if (a == "-showcase-record")
        o.record_path = args.value(a);
    else if (a == "-speed")
        o.time_scale = float(args.real(a));
    else if (a == "-turbo")
        o.turbo = true;
    else if (a == "-walls")
        o.walls = true;
    else if (a == "-cam")
        read_camera(args.value(a), o.cam);
    else if (a == "-quit")
        o.quit_after = args.real(a);
    else if (a == "-shot")
        o.shot_path = args.value(a);
    else if (a == "-shot-at")
        o.shot_at = args.real(a);
    else if (a == "-fixed-dt")
        o.fixed_dt = args.real(a);
    else if (a == "-keys")
        read_keys(args.value(a), o.keys);
    else
        return false;
    return true;
}

bool read_net_switch(const std::string& a, Arguments& args, Options& o) {
    if (a == "-net-host")
        o.net_host = args.number(a);
    else if (a == "-net-join")
        o.net_join = args.value(a);
    else if (a == "-net-port")
        o.net_port = args.number(a);
    else if (a == "-net-name")
        o.net_name = args.value(a);
    else if (a == "-net-line")
        read_net_line(args.value(a), o);
    else if (a == "-lobby")
        o.lobby = lobby_choice(args.value(a));
    else if (a == "-match-report")
        o.match_report = on_off(a, args.value(a));
    else
        return false;
    return true;
}

void check_choices(const Options& o) {
    if (!o.mode.empty() && !is_one_of(o.mode, {"menu", "race", "track", "car"}))
        throw usage_error("Unknown mode " + o.mode);
    if (!o.window.empty() && !is_one_of(o.window, {"windowed", "borderless", "exclusive"}))
        throw usage_error("Unknown window mode " + o.window);
    if (!o.borders.empty() && !is_one_of(o.borders, {"blur", "black"}))
        throw usage_error("-borders takes blur or black");
    if (!o.renderer.empty() && !render::parse_backend(o.renderer))
        throw usage_error("-renderer takes auto, d3d9 or opengl");
    if (!o.look.empty() && !render::parse_look(o.look)) throw usage_error("-look takes original or enhanced");
    if (!o.reflections.empty() && !render::parse_reflections(o.reflections))
        throw usage_error("-reflections takes screen or original");
    if (!o.gamma.empty() && !render::parse_gamma(o.gamma)) throw usage_error("-gamma takes original or console");
    if (o.event_id < -1 || o.event_id > 255) throw usage_error("-event-id takes 0..255");
    if (!o.profile_dir.empty() && !o.career_file.empty()) throw usage_error("-career and -profiles exclude each other");
    // Without -career the result would go into the real save game beside the exe.
    if (o.event_id >= 0 && o.career_file.empty()) throw usage_error("-event-id needs -career <savegame.txt>");
}

// -showcase-record and -showcase are runs of the autopilot.
void apply_recording(Options& o) {
    if (!o.record_path.empty()) {
        if (o.showcase || o.turbo || o.mute) throw usage_error("-showcase-record excludes -showcase, -turbo and -mute");
        o.autopilot = true;
        o.integer_scale = 0;    // 2x would leave a border all around at 1920x1080, this way the surface is 1440x1080
        o.fixed_dt = 1.0 / 60;  // one picture per step, the same step as in the check run with -turbo
    }
    if (o.showcase) o.autopilot = true;
}

void check_autopilot(Options& o) {
    if (o.autopilot_from < 0 || o.autopilot_from > 255 || o.autopilot_to < 0 || o.autopilot_to > 255)
        throw usage_error("-autopilot-from and -autopilot-to take 0..255");
    if ((o.autopilot_from || o.autopilot_to) && !o.autopilot)
        throw usage_error("-autopilot-from and -autopilot-to need -autopilot");
    if (!o.autopilot) return;
    // The autopilot begins at the program start and goes the way of a player, with profiles of its own.
    if (o.event_id >= 0 || !o.career_file.empty() || !o.mode.empty() || !o.keys.empty() || o.autodrive)
        throw usage_error("-autopilot excludes -mode, -keys, -autodrive, -career and -event-id");
    if (o.profile_dir.empty()) o.profile_dir = program_file("nfsu-autopilot");
}

void apply_showcase(Options& o) {
    if (!o.showcase_window.empty() &&
        (o.showcase_window.size() != 4 || o.showcase_window[2] < 320 || o.showcase_window[3] < 240))
        throw usage_error("-showcase-window needs x,y,width,height");
    if (o.showcase) {
        o.showcase_speed = (std::min)(20.0f, (std::max)(0.5f, o.showcase_speed));
        if (!o.showcase_sound) o.mute = true;
    } else if (o.autopilot) {
        set_background_mode();
    }
}

void apply_background(Options& o) {
    // Unattended runs always in the background; child processes inherit the variable too.
    if (o.background || o.turbo || !o.shot_path.empty() || o.quit_after > 0) set_background_mode();
    if (o.turbo && o.fixed_dt <= 0) o.fixed_dt = 1.0 / 60;  // the step of a smooth game, only without waiting
    o.background = background_mode();
}

void clamp_race_values(Options& o) {
    if (o.time_scale < 0.1f) o.time_scale = 0.1f;
    if (o.time_scale > 20) o.time_scale = 20;
    if (o.laps < 1) o.laps = 1;
    if (o.opponents < 0) o.opponents = 0;
    if (o.opponents > 3) o.opponents = 3;
    if (o.tune < 0 || o.tune > 3) o.tune = 0;
    if (o.difficulty < 0 || o.difficulty > 2) o.difficulty = 1;
}

void check_net_options(const Options& o) {
    if (o.net_host == 0 && o.net_join.empty()) return;
    if (o.net_host != 0 && !o.net_join.empty()) throw usage_error("-net-host and -net-join exclude each other");
    if (o.net_host != 0 && (o.net_host < 2 || o.net_host > 4)) throw usage_error("-net-host takes 2..4 players");
    if (o.net_port < 0 || o.net_port > 65535) throw usage_error("-net-port takes 1..65535");
    if (o.event == "freerun") throw usage_error("-event freerun has no net race");
    // Every game has to run as fast as the others.
    if (o.fixed_dt > 0 || o.turbo || o.time_scale != 1 || o.autopilot || o.event_id >= 0)
        throw usage_error("-net-host and -net-join exclude -fixed-dt, -turbo, -speed, -autopilot and -event-id");
}

}  // namespace

const char* usage() {
    return "nfsu.exe [-data <game folder>] [-mode menu|race|track|car] [-track 1001] [-car RX7] [-car2 SKYLINE]\n"
           "          [-paint GLOSS_L1_COLOR03] [-rim BBS_STYLE01_17_23] [-laps 2] [-tune 0..3] [-opponents 3] "
           "[-reverse]\n"
           "          [-event circuit|sprint|knockout|freerun|drag|drift] [-difficulty 0..2] [-traffic 0..3]\n"
           "          [-street-props original|return|off] [-start-scene on|off]\n"
           "          [-autodrive] [-mute] [-background] [-debug] [-walls] [-cam x,y,z,yaw,pitch] [-keys "
           "accept,wait,mouse:X:Y,click:X:Y,drag:X:Y,wheel]\n"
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
    // Watching: nfsu.ini is neither read nor written, never full screen.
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

Options parse_options(const std::vector<std::string>& arguments) {
    Options o;
    o.data_dir = program_directory();
    Arguments args(arguments);
    while (!args.done()) {
        const std::string a = args.next_switch();
        if (!read_race_switch(a, args, o) && !read_setup_switch(a, args, o) && !read_run_switch(a, args, o) &&
            !read_net_switch(a, args, o))
            throw usage_error("Unknown option " + a);
    }
    check_choices(o);
    apply_recording(o);
    check_autopilot(o);
    apply_showcase(o);
    apply_background(o);
    clamp_race_values(o);
    if (!is_one_of(o.event, {"circuit", "sprint", "knockout", "freerun", "drag", "drift"}))
        throw usage_error("Unknown event type " + o.event);
    check_net_options(o);
    return o;
}

}  // namespace nfsu::app
