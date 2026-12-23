#include "launcher_logic.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace nfsu::launcher {
namespace {

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::vector<std::string> split(const std::string& s, char separator) {
    std::vector<std::string> out;
    std::istringstream in(s);
    std::string part;
    while (std::getline(in, part, separator)) out.push_back(part);
    if (!s.empty() && s.back() == separator) out.emplace_back();
    return out;
}

bool contains(const std::vector<std::string>& list, const std::string& s) {
    return std::find(list.begin(), list.end(), s) != list.end();
}

// Ganze Zeichenkette als Zahl (Punkt als Dezimalzeichen, C-Locale).
bool parse_number(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    return end == s.c_str() + s.size();
}

// Wert, wie ihn die Engine lesen soll: ohne Leerzeichen am Rand, bei Zahlen mit Dezimalpunkt.
std::string normalized(const SwitchInfo& info, const std::string& value) {
    std::string v = trim(value);
    if (info.kind == SwitchKind::Number) std::replace(v.begin(), v.end(), ',', '.');
    return v;
}

bool valid(const SwitchInfo& info, const std::string& v) {
    double n = 0;
    switch (info.kind) {
        case SwitchKind::Flag:
            return v == "1";
        case SwitchKind::Choice:
            return contains(split(info.choices, '|'), v);
        case SwitchKind::Whole:
            return v.find_first_not_of("0123456789") == std::string::npos && parse_number(v, n) && n >= info.min &&
                   n <= info.max;
        case SwitchKind::Number:
            return parse_number(v, n) && n >= info.min && n <= info.max;
        case SwitchKind::Text:
            return v.find_first_of("\r\n") == std::string::npos;
        case SwitchKind::Camera: {
            const std::vector<std::string> parts = split(v, ',');
            if (parts.size() != 5) return false;
            for (const std::string& p : parts)
                if (!parse_number(trim(p), n)) return false;
            return true;
        }
        case SwitchKind::Keys: {
            // Namen wie frontend/menu_input.h, parse_menu_key; dazu "pause" (hält ein Rennen an) und "escape".
            const std::vector<std::string> names = {"up",   "down",      "left",   "right", "accept", "enter",
                                                    "back", "customize", "delete", "quit",  "escape", "pause"};
            for (const std::string& k : split(v, ',')) {
                const bool typed = k.compare(0, 5, "type:") == 0 && k.size() > 5;
                const bool captured = k.compare(0, 4, "key:") == 0 && parse_key_name(k.substr(4));
                if (!k.empty() && !contains(names, k) && !typed && !captured) return false;
            }
            return true;
        }
    }
    return false;
}

std::string expected(const SwitchInfo& info) {
    char buf[160];
    switch (info.kind) {
        case SwitchKind::Choice:
            return std::string("one of ") + info.choices;
        case SwitchKind::Whole:
        case SwitchKind::Number:
            std::snprintf(buf, sizeof(buf), "%s from %g to %g",
                          info.kind == SwitchKind::Whole ? "a whole number" : "a number", info.min, info.max);
            return buf;
        case SwitchKind::Camera:
            return "x,y,z,yaw,pitch (five numbers with a decimal point)";
        case SwitchKind::Keys:
            return "up, down, left, right, accept, back, customize, delete, quit, escape, pause, type:<text> or "
                   "key:<name>, separated by commas";
        default:
            return "a single line of text";
    }
}

}  // namespace

const std::vector<SwitchInfo>& engine_switches() {
    // Grenzen wie app/options.cpp; was dort nur abgeschnitten wird, lehnt der Launcher vorher ab.
    static const std::vector<SwitchInfo> switches = {
        {"mode", SwitchKind::Choice, "menu|race|track|car", 0, 0},
        {"track", SwitchKind::Whole, "", 1, 9999},
        {"car", SwitchKind::Text, "", 0, 0},
        {"paint", SwitchKind::Text, "", 0, 0},
        {"rim", SwitchKind::Text, "", 0, 0},
        {"event", SwitchKind::Choice, "circuit|sprint|knockout|drag|drift", 0, 0},
        {"laps", SwitchKind::Whole, "", 1, 99},
        {"opponents", SwitchKind::Choice, "0|1|2|3", 0, 0},
        {"difficulty", SwitchKind::Choice, "0|1|2", 0, 0},
        {"tune", SwitchKind::Choice, "0|1|2|3", 0, 0},
        {"traffic", SwitchKind::Choice, "0|1|2|3", 0, 0},
        {"reverse", SwitchKind::Flag, "", 0, 0},
        {"autodrive", SwitchKind::Flag, "", 0, 0},
        {"overcar", SwitchKind::Text, "", 0, 0},
        {"speed", SwitchKind::Number, "", 0.1, 20},
        {"mute", SwitchKind::Flag, "", 0, 0},
        {"debug", SwitchKind::Flag, "", 0, 0},
        {"walls", SwitchKind::Flag, "", 0, 0},
        {"cam", SwitchKind::Camera, "", 0, 0},
        {"keys", SwitchKind::Keys, "", 0, 0},
        {"career", SwitchKind::Text, "", 0, 0},
        {"profiles", SwitchKind::Text, "", 0, 0},
        {"event-id", SwitchKind::Whole, "", 0, 255},
        {"autopilot", SwitchKind::Flag, "", 0, 0},
        {"autopilot-from", SwitchKind::Whole, "", 0, 255},
        {"autopilot-to", SwitchKind::Whole, "", 0, 255},
        {"showcase", SwitchKind::Flag, "", 0, 0},
        {"showcase-window", SwitchKind::Text, "", 0, 0},
        {"showcase-speed", SwitchKind::Number, "", 0.5, 20},
        {"showcase-sound", SwitchKind::Flag, "", 0, 0},
        {"showcase-hold", SwitchKind::Flag, "", 0, 0},
        {"showcase-nomusic", SwitchKind::Flag, "", 0, 0},
        {"showcase-record", SwitchKind::Text, "", 0, 0},
        {"background", SwitchKind::Flag, "", 0, 0},
        {"shot", SwitchKind::Text, "", 0, 0},
        {"shot-at", SwitchKind::Number, "", 0, 86400},
        {"quit", SwitchKind::Number, "", 0.1, 86400},
        {"fixed-dt", SwitchKind::Number, "", 0.001, 0.1},
        {"turbo", SwitchKind::Flag, "", 0, 0},
        {"movie", SwitchKind::Text, "", 0, 0},
    };
    return switches;
}

const std::vector<const char*>& covered_switches() {
    static const std::vector<const char*> names = {"data", "window", "res", "integer", "borders", "skipintro", "intro"};
    return names;
}

const std::vector<const char*>& one_time_switches() {
    // -autopilot and -showcase* start a run instead of the game, -autopilot-from/-to alone make the engine refuse.
    static const std::vector<const char*> names = {"background",     "shot",
                                                   "shot-at",        "quit",
                                                   "turbo",          "autopilot",
                                                   "autopilot-from", "autopilot-to",
                                                   "showcase",       "showcase-window",
                                                   "showcase-speed", "showcase-sound",
                                                   "showcase-hold",  "showcase-nomusic",
                                                   "showcase-record"};
    return names;
}

const std::vector<const char*>& covered_ini_keys() {
    // Die Anzeige- und Startschlüssel hier, dazu alle des OPTIONS-Menüs (eigene Felder, option_page.cpp).
    static const std::vector<const char*> keys = [] {
        std::vector<const char*> all = {"window",  "fullscreen", "width",      "height",
                                        "integer", "borders",    "skip_intro", "traffic"};
        for (const OptionField& f : option_fields()) all.push_back(f.key);
        return all;
    }();
    return keys;
}

std::string check_switches(const SwitchValues& values) {
    for (const SwitchInfo& info : engine_switches()) {
        const auto it = values.find(info.name);
        if (it == values.end()) continue;
        const std::string v = normalized(info, it->second);
        if (!v.empty() && !valid(info, v))
            return std::string("-") + info.name + ": \"" + v + "\" is not valid, expected " + expected(info) + ".";
    }
    return "";
}

std::string quote_argument(const std::string& argument) {
    if (!argument.empty() && argument.find_first_of(" \t\"") == std::string::npos) return argument;
    std::string out = "\"";
    size_t backslashes = 0;
    for (const char c : argument) {
        if (c == '\\') {
            ++backslashes;
            continue;
        }
        if (c == '"')
            out.append(backslashes * 2 + 1, '\\');
        else
            out.append(backslashes, '\\');
        backslashes = 0;
        out += c;
    }
    out.append(backslashes * 2, '\\');  // vor dem schließenden Anführungszeichen
    return out + "\"";
}

std::string engine_arguments(const std::string& game_dir, const SwitchValues& values, const Settings* display) {
    std::string out = "-data " + quote_argument(game_dir);
    for (const SwitchInfo& info : engine_switches()) {
        const auto it = values.find(info.name);
        if (it == values.end()) continue;
        const std::string v = normalized(info, it->second);
        if (v.empty()) continue;
        out += std::string(" -") + info.name;
        if (info.kind != SwitchKind::Flag) out += " " + quote_argument(v);
    }
    if (display) {
        const DisplaySettings& d = display->display;
        out += std::string(" -window ") + window_mode_name(d.mode);
        if (d.width > 0 && d.height > 0) out += " -res " + std::to_string(d.width) + "x" + std::to_string(d.height);
        out += std::string(" -integer ") + (d.integer_scale ? "1" : "0");
        out += std::string(" -borders ") + (d.blur_borders ? "blur" : "black");
        out += display->skip_intro ? " -skipintro" : " -intro";
        const auto traffic = values.find("traffic");
        if (!display->traffic && (traffic == values.end() || trim(traffic->second).empty())) out += " -traffic 0";
    }
    return out;
}

bool parse_window_size(const std::string& width, const std::string& height, DisplaySettings& out) {
    const std::string w = trim(width), h = trim(height);
    if ((w.empty() || w == "0") && (h.empty() || h == "0")) {
        out.width = out.height = 0;
        return true;
    }
    const SwitchInfo wi{"width", SwitchKind::Whole, "", 320, 16384}, hi{"height", SwitchKind::Whole, "", 240, 16384};
    if (!valid(wi, w) || !valid(hi, h)) return false;
    out.width = std::atoi(w.c_str());
    out.height = std::atoi(h.c_str());
    return true;
}

namespace {

bool is_one_time(const std::string& name) {
    const std::vector<const char*>& names = one_time_switches();
    return std::any_of(names.begin(), names.end(), [&](const char* s) { return name == s; });
}

}  // namespace

LauncherConfig parse_launcher_config(const std::string& text) {
    LauncherConfig c;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        const size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        if (value.empty()) continue;
        if (key == "game_dir")
            c.game_dir = value;
        else if (key == "display_as_switches")
            c.display_as_switches = value == "1";
        else
            for (const SwitchInfo& info : engine_switches())
                if (key == info.name && !is_one_time(key)) c.switches[key] = value;
    }
    return c;
}

std::string format_launcher_config(const LauncherConfig& config) {
    std::string out = "# re-nfsu launcher. The settings of the game itself are in nfsu.ini.\n";
    if (!config.game_dir.empty()) out += "game_dir = " + config.game_dir + "\n";
    if (config.display_as_switches) out += "display_as_switches = 1\n";
    for (const SwitchInfo& info : engine_switches()) {
        if (is_one_time(info.name)) continue;
        const auto it = config.switches.find(info.name);
        if (it != config.switches.end() && !trim(it->second).empty())
            out += std::string(info.name) + " = " + trim(it->second) + "\n";
    }
    return out;
}

bool load_launcher_config(const std::string& path, LauncherConfig& config) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream text;
    text << f.rdbuf();
    config = parse_launcher_config(text.str());
    return true;
}

bool save_launcher_config(const std::string& path, const LauncherConfig& config) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << format_launcher_config(config);
    return static_cast<bool>(f);
}

}  // namespace nfsu::launcher
