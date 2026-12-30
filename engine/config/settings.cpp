#include "config/settings.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <sstream>

#include "core/file.h"

namespace nfsu {
namespace {

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

bool is_known_key(const std::string& k) {
    return k == "window" || k == "fullscreen" || k == "width" || k == "height" || k == "integer" || k == "borders" ||
           k == "renderer" || k == "look" || k == "reflections" || k == "gamma" || k == "vsync" || k == "skip_intro" ||
           k == "traffic" || k == "street_props" || k == "start_scene" || k == "cheats" || k == "language" ||
           k == kSongsKey || k == kOwnSongsKey || k == kMusicFolderKey || k == "multi_track" || k == "lobby" ||
           k == "match_report" || k == re::perf::kLevelKey || k == re::perf::kCornerKey || is_graphics_key(k) ||
           find_option_field(k) != nullptr;
}

std::string read_text(const std::string& path, bool& found) {
    std::optional<std::string> text = read_text_file(path);
    found = text.has_value();
    return text.value_or(std::string());
}

// Window and picture. false: not one of these keys, or not a valid value.
bool set_display(DisplaySettings& d, const std::string& key, const std::string& value) {
    const int number = std::atoi(value.c_str());
    WindowMode m;
    if (key == "window" && parse_window_mode(value, m))
        d.mode = m;
    else if (key == "fullscreen" && parse_window_mode(value, m) && m != WindowMode::Windowed)
        d.fullscreen = m;
    else if (key == "width" && number >= 320)
        d.width = number;
    else if (key == "height" && number >= 240)
        d.height = number;
    else if (key == "integer" && (value == "0" || value == "1"))
        d.integer_scale = value == "1";
    else if (key == "borders" && (value == "blur" || value == "black"))
        d.blur_borders = value == "blur";
    else if (key == "vsync" && (value == "0" || value == "1"))
        d.vsync = value == "1";
    else if (key == "renderer")
        d.renderer = render::parse_backend(value).value_or(d.renderer);
    else if (key == "look")
        d.look = render::parse_look(value).value_or(d.look);
    else if (key == "reflections")
        d.reflections = render::parse_reflections(value).value_or(d.reflections);
    else if (key == "gamma")
        d.gamma = render::parse_gamma(value).value_or(d.gamma);
    else
        return false;
    return true;
}

// The switches that are 0 or 1. false: another key or another value.
bool set_flag(Settings& s, const std::string& key, const std::string& value) {
    const std::pair<const char*, bool Settings::*> flags[] = {{"skip_intro", &Settings::skip_intro},
                                                              {"start_scene", &Settings::start_scene},
                                                              {"multi_track", &Settings::multi_track},
                                                              {"cheats", &Settings::cheats},
                                                              {"match_report", &Settings::match_report}};
    if (value != "0" && value != "1") return false;
    for (const auto& [name, member] : flags)
        if (key == name) {
            s.*member = value == "1";
            return true;
        }
    return false;
}

// The switches of the game, outside the display. false: another key or a value it does not take.
bool set_switch(Settings& s, const std::string& key, const std::string& value) {
    if (set_flag(s, key, value)) return true;
    if (key == "traffic" && (value == "original" || value == "off"))
        s.traffic = value == "original";
    else if (key == re::perf::kLevelKey)
        s.performance_display = re::perf::level_from(value);
    else if (key == re::perf::kCornerKey)
        s.performance_corner = re::perf::corner_from(value);
    else if (key == "street_props" && parse_street_props(value))
        s.street_props = parse_street_props(value).value_or(s.street_props);
    else if (key == "lobby" && is_lobby_setting(value))
        s.lobby = value;
    else if (key == "language" && (value == "auto" || find_language(value)))
        s.language = value == "auto" ? "auto" : find_language(value)->name;
    else
        return false;
    return true;
}

}  // namespace

bool is_lobby_setting(const std::string& value) {
    const size_t colon = value.find(':');
    const std::string host = value.substr(0, colon);
    const auto allowed = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-';
    };
    if (host.empty() || host.size() > 253 || !std::all_of(host.begin(), host.end(), allowed)) return false;
    if (colon == std::string::npos) return true;
    const std::string port = value.substr(colon + 1);
    const bool number = !port.empty() && port.size() <= 5 && port.find_first_not_of("0123456789") == std::string::npos;
    return number && std::atoi(port.c_str()) >= 1 && std::atoi(port.c_str()) <= 65535;
}

bool split_setting_line(std::string line, std::string& key, std::string& value) {
    const size_t c = line.find_first_of("#;");
    if (c != std::string::npos) line.erase(c);
    const size_t eq = line.find('=');
    if (eq == std::string::npos) return false;
    key = trim(line.substr(0, eq));
    value = trim(line.substr(eq + 1));
    return !key.empty();
}

void parse_settings(const std::string& text, Settings& s) {
    std::istringstream in(text);
    std::string line, key, value;
    while (std::getline(in, line)) {
        if (!split_setting_line(line, key, value)) continue;
        if (key == kMusicFolderKey)  // folder names may have a # or ;
            s.music_folder = trim(line.substr(line.find('=') + 1));
        else if (is_graphics_key(key))
            set_graphics_key(s.graphics, key, value);
        else if (!set_switch(s, key, value) && !set_display(s.display, key, value))
            set_option(s.options, key, value);  // unknown or not valid: nothing changes
    }
    DisplaySettings& d = s.display;
    if (d.mode != WindowMode::Windowed) d.fullscreen = d.mode;
}

std::string format_settings(const Settings& s, const std::string& previous) {
    const DisplaySettings& d = s.display;
    char buf[1024];
    std::snprintf(buf, sizeof(buf),
                  "# Settings of re-nfsu (nfsu.exe and its launcher). Unknown keys are kept.\n"
                  "window = %s\nfullscreen = %s\nwidth = %d\nheight = %d\ninteger = %d\nborders = %s\nvsync = %d\n"
                  "renderer = %s\nlook = %s\nreflections = %s\ngamma = %s\nskip_intro = %d\n"
                  "traffic = %s\nstreet_props = %s\nstart_scene = %d\nmulti_track = %d\ncheats = %d\nlanguage = %s\n",
                  window_mode_name(d.mode), window_mode_name(d.fullscreen), d.width, d.height, d.integer_scale ? 1 : 0,
                  d.blur_borders ? "blur" : "black", d.vsync ? 1 : 0, render::backend_name(d.renderer),
                  render::look_name(d.look), render::reflections_name(d.reflections), render::gamma_name(d.gamma),
                  s.skip_intro ? 1 : 0, s.traffic ? "original" : "off", street_props_name(s.street_props),
                  s.start_scene ? 1 : 0, s.multi_track ? 1 : 0, s.cheats ? 1 : 0, s.language.c_str());
    std::string out = buf;
    out += "lobby = " + s.lobby + "\n";
    out += std::string("match_report = ") + (s.match_report ? "1" : "0") + "\n";
    out += std::string(re::perf::kLevelKey) + " = " + re::perf::kLevelNames[int(s.performance_display)] + "\n";
    out += std::string(re::perf::kCornerKey) + " = " + re::perf::kCornerNames[int(s.performance_corner)] + "\n";
    out += std::string(kMusicFolderKey) + " = " + s.music_folder + "\n";
    for (const char* key : graphics_keys())
        if (const auto value = graphics_key_value(s.graphics, key)) out += std::string(key) + " = " + *value + "\n";
    for (const OptionField& f : option_fields())
        out += std::string(f.key) + " = " + option_value(s.options, f.key) + "\n";
    for (const char* songs : {kSongsKey, kOwnSongsKey})
        out += std::string(songs) + " = " + option_value(s.options, songs) + "\n";
    std::istringstream in(previous);
    std::string line, key, value;
    while (std::getline(in, line))
        if (split_setting_line(line, key, value) && !is_known_key(key)) out += trim(line) + "\n";
    return out;
}

bool load_settings(const std::string& path, Settings& s) {
    bool found = false;
    const std::string text = read_text(path, found);
    if (found) parse_settings(text, s);
    return found;
}

bool save_settings(const std::string& path, const Settings& s) {
    bool found = false;
    const std::string previous = read_text(path, found);
    return write_text_file(path, format_settings(s, previous));
}

}  // namespace nfsu
