#include "config/menu_entries.h"

#include <cstdlib>
#include <cstring>
#include <iterator>
#include <memory>

#include "config/bindings.h"

namespace nfsu {
namespace {

using re::menu::Entry;
using re::menu::Kind;

constexpr const char* kSection = "nfsu";

struct Spec {
    const char* id;  // zugleich der Schlüssel in nfsu.ini
    const char* tab;
    const char* label;
    Kind kind;
    const char* choices;  // Choice: Namen mit '|'; Number: "min|max"
};

// Reihenfolge und Beschriftung wie der Launcher (englisch). Die Ton-, Spiel- und Belegungszeilen entsprechen
// option_fields(); der Test internal_menu_covers_option_fields hält beide gleich.
constexpr Spec kSpecs[] = {
    {"integer", "Interface", "Whole-number interface scaling", Kind::Toggle, nullptr},
    {"borders", "Interface", "Borders around menu", Kind::Choice, "blur|black"},
    {"performance_display", "Interface", "Performance display", Kind::Choice, "off|small|detailed"},
    {"performance_corner", "Interface", "Corner of the display", Kind::Choice,
     "top_left|top_right|bottom_left|bottom_right"},
    {"window", "Graphics", "Window mode", Kind::Choice, "windowed|borderless|exclusive"},
    {"fullscreen", "Graphics", "Alt+Enter switches to", Kind::Choice, "borderless|exclusive"},
    {"vsync", "Graphics", "VSync", Kind::Toggle, nullptr},
    {"volume_master", "Sound", "Volume", Kind::Number, "0|10"},
    {"volume_speech", "Sound", "Speech and movie volume", Kind::Number, "0|10"},
    {"volume_music", "Sound", "Music volume", Kind::Number, "0|10"},
    {"volume_sfx", "Sound", "Sound effects volume", Kind::Number, "0|10"},
    {"volume_car", "Sound", "Car volume", Kind::Number, "0|10"},
    {"volume_tire", "Sound", "Tire volume", Kind::Number, "0|10"},
    {"trax_play", "Sound", "EA Trax play mode", Kind::Choice, "sequential|random"},
    {"skip_intro", "Game", "Skip intro movies", Kind::Toggle, nullptr},
    {"traffic", "Game", "Traffic", Kind::Choice, "original|off"},
    {"street_props", "Game", "Street props", Kind::Choice, "original|return|off"},
    {"start_scene", "Game", "Start scene", Kind::Toggle, nullptr},
    {"transmission", "Game", "Transmission", Kind::Choice, "auto|manual"},
    {"stability_control", "Game", "Stability control", Kind::Toggle, nullptr},
    {"shift_assist", "Game", "Shift assist (drag)", Kind::Toggle, nullptr},
    {"drag_damage", "Game", "Damage (drag)", Kind::Toggle, nullptr},
    {"drag_dark_lamps", "Game", "Broken lamps go dark (drag)", Kind::Toggle, nullptr},
    {"vibration", "Game", "Vibration and force feedback", Kind::Toggle, nullptr},
    {"speed_units", "Game", "Speedometer units", Kind::Choice, "kmh|mph"},
    {"track_map", "Game", "Track map", Kind::Choice, "3d|2d|off"},
    {"drive_camera", "Game", "Drive camera", Kind::Choice, "far|close|bumper"},
    {"jump_camera", "Game", "Jump camera", Kind::Choice, "0|64|128|192|255"},
    {"drag_cameras", "Game", "Drag cameras", Kind::Toggle, nullptr},
    {"drag_track_line", "Game", "Track line (drag)", Kind::Toggle, nullptr},
    {"hud_gauges", "Game", "HUD gauges", Kind::Toggle, nullptr},
    {"hud_position", "Game", "HUD position", Kind::Toggle, nullptr},
    {"hud_leader_board", "Game", "HUD leader board", Kind::Toggle, nullptr},
    {"hud_lap_info", "Game", "HUD lap info", Kind::Toggle, nullptr},
    {"hud_split_time", "Game", "HUD split time", Kind::Choice, "leader|record|best|last|off"},
    {"hud_score", "Game", "HUD score", Kind::Toggle, nullptr},
    {"hud_mirror", "Game", "Rearview mirror (bumper camera)", Kind::Toggle, nullptr},
    {"bind_steer_left", "Controls", "Steering (left)", Kind::Key, nullptr},
    {"bind_steer_right", "Controls", "Steering (right)", Kind::Key, nullptr},
    {"bind_throttle", "Controls", "Throttle", Kind::Key, nullptr},
    {"bind_brake", "Controls", "Brake/Reverse", Kind::Key, nullptr},
    {"bind_handbrake", "Controls", "E-brake", Kind::Key, nullptr},
    {"bind_nitrous", "Controls", "Nitrous boost", Kind::Key, nullptr},
    {"bind_shift_up", "Controls", "Shift up", Kind::Key, nullptr},
    {"bind_shift_down", "Controls", "Shift down", Kind::Key, nullptr},
    {"bind_look_back", "Controls", "Look back", Kind::Key, nullptr},
    {"bind_camera", "Controls", "Camera change", Kind::Key, nullptr},
    {"bind_reset", "Controls", "Reset car", Kind::Key, nullptr},
    {"bind_pause", "Controls", "Pause game", Kind::Key, nullptr},
    {"bind_clutch", "Controls", "Clutch (drag, without shift assist)", Kind::Key, nullptr},
    {"bind_menu", "Controls", "Internal menu (in game)", Kind::Key, nullptr},
    {"bind2_steer_left", "Player 2", "Steering (left)", Kind::Key, nullptr},
    {"bind2_steer_right", "Player 2", "Steering (right)", Kind::Key, nullptr},
    {"bind2_throttle", "Player 2", "Throttle", Kind::Key, nullptr},
    {"bind2_brake", "Player 2", "Brake/Reverse", Kind::Key, nullptr},
    {"bind2_handbrake", "Player 2", "E-brake", Kind::Key, nullptr},
    {"bind2_nitrous", "Player 2", "Nitrous boost", Kind::Key, nullptr},
    {"bind2_shift_up", "Player 2", "Shift up", Kind::Key, nullptr},
    {"bind2_shift_down", "Player 2", "Shift down", Kind::Key, nullptr},
    {"bind2_look_back", "Player 2", "Look back", Kind::Key, nullptr},
    {"bind2_camera", "Player 2", "Camera change", Kind::Key, nullptr},
    {"bind2_reset", "Player 2", "Reset car", Kind::Key, nullptr},
    {"bind2_pause", "Player 2", "Pause game", Kind::Key, nullptr},
    {"bind2_clutch", "Player 2", "Clutch (drag, without shift assist)", Kind::Key, nullptr},
    {"save_career", "Saves", "Save career now", Kind::Action, nullptr},
};

constexpr const char* kTeleporter = "Teleporter";
constexpr const char* kKits[] = {"As carried", "As in a new game", "Everything"};
constexpr const char* kTeleporterLabels[][2] = {
    {"tp_kit", "After the jump"}, {"tp_event", "Career event"}, {"tp_go_event", "Start the event"},
    {"tp_track", "Track"},        {"tp_reverse", "Reverse"},    {"tp_go_track", "Start on the track"},
};

// Namen eines Choice als Felder von const char*, die so lange leben wie das Programm.
struct Names {
    std::vector<std::string> text;
    std::vector<const char*> pointer;
};

std::unique_ptr<Names> split_names(const char* choices) {
    auto n = std::make_unique<Names>();
    std::string rest = choices;
    for (size_t at = 0; (at = rest.find('|')) != std::string::npos; rest.erase(0, at + 1))
        n->text.push_back(rest.substr(0, at));
    n->text.push_back(rest);
    for (const std::string& s : n->text) n->pointer.push_back(s.c_str());
    return n;
}

// Zeilen, die die ini als on/off schreibt (nicht als 0/1).
bool is_on_off(const std::string& key) {
    return key.compare(0, 4, "hud_") == 0;
}

const char* flag_text(bool on) {
    return on ? "1" : "0";
}

std::string read_value(const Settings& s, const std::string& key) {
    const DisplaySettings& d = s.display;
    if (key == "window") return window_mode_name(d.mode);
    if (key == "fullscreen") return window_mode_name(d.fullscreen);
    if (key == "integer") return flag_text(d.integer_scale);
    if (key == "borders") return d.blur_borders ? "blur" : "black";
    if (key == "vsync") return flag_text(d.vsync);
    if (key == "skip_intro") return flag_text(s.skip_intro);
    if (key == re::perf::kLevelKey) return re::perf::kLevelNames[int(s.performance_display)];
    if (key == re::perf::kCornerKey) return re::perf::kCornerNames[int(s.performance_corner)];
    if (key == "traffic") return s.traffic ? "original" : "off";
    if (key == "street_props") return street_props_name(s.street_props);
    if (key == "start_scene") return flag_text(s.start_scene);
    if (is_binding_key(key)) return key_name(binding_key(s.options, key, 0));
    std::string v = option_value(s.options, key);
    if (is_on_off(key)) return flag_text(v == "on");
    return v;
}

void write_value(Settings& s, const std::string& key, const std::string& value) {
    DisplaySettings& d = s.display;
    WindowMode m = WindowMode::Windowed;
    if (key == "window") {
        if (parse_window_mode(value, m)) d.mode = m;
    } else if (key == "fullscreen") {
        if (parse_window_mode(value, m) && m != WindowMode::Windowed) d.fullscreen = m;
    } else if (key == "integer") {
        d.integer_scale = value == "1";
    } else if (key == "borders") {
        d.blur_borders = value != "black";
    } else if (key == "vsync") {
        d.vsync = value != "0";
    } else if (key == "skip_intro") {
        s.skip_intro = value == "1";
    } else if (key == re::perf::kLevelKey) {
        s.performance_display = re::perf::level_from(value);
    } else if (key == re::perf::kCornerKey) {
        s.performance_corner = re::perf::corner_from(value);
    } else if (key == "traffic") {
        s.traffic = value != "off";
    } else if (key == "street_props") {
        s.street_props = parse_street_props(value).value_or(StreetPropsMode::Original);
    } else if (key == "start_scene") {
        s.start_scene = value == "1";
    } else if (is_binding_key(key)) {
        set_binding_key(s.options, key, 0, parse_key_name(value));
    } else {
        set_option(s.options, key, is_on_off(key) ? (value == "1" ? "on" : "off") : value);
    }
}

}  // namespace

const std::vector<Entry>& internal_menu_entries() {
    static const std::vector<std::unique_ptr<Names>> names_storage = [] {
        std::vector<std::unique_ptr<Names>> v;
        for (const Spec& sp : kSpecs) v.push_back(sp.kind == Kind::Choice ? split_names(sp.choices) : nullptr);
        return v;
    }();
    static const std::vector<Entry> entries = [] {
        std::vector<Entry> out;
        for (size_t i = 0; i < std::size(kSpecs); ++i) {
            const Spec& sp = kSpecs[i];
            Entry e{sp.id, sp.tab, sp.kind};
            if (sp.kind != Kind::Action) {
                e.section = kSection;
                e.key = sp.id;
            }
            if (sp.kind == Kind::Number) {
                e.min = std::atoi(sp.choices);
                e.max = std::atoi(std::strchr(sp.choices, '|') + 1);
            } else if (sp.kind == Kind::Choice) {
                e.names = names_storage[i]->pointer.data();
                e.max = int(names_storage[i]->pointer.size()) - 1;
            }
            out.push_back(e);
        }
        return out;
    }();
    return entries;
}

std::string internal_menu_label(std::string_view id) {
    for (const Spec& sp : kSpecs)
        if (id == sp.id) return sp.label;
    for (const auto& row : kTeleporterLabels)
        if (id == row[0]) return row[1];
    return std::string(id);
}

std::vector<Entry> teleporter_entries(const std::vector<const char*>& events, const std::vector<const char*>& tracks) {
    const auto choice = [](const char* id, const char* const* names, size_t count) {
        Entry e{id, kTeleporter, Kind::Choice};
        e.names = names;
        e.max = int(count) - 1;
        return e;
    };
    return {choice("tp_kit", kKits, std::size(kKits)),  choice("tp_event", events.data(), events.size()),
            {"tp_go_event", kTeleporter, Kind::Action}, choice("tp_track", tracks.data(), tracks.size()),
            {"tp_reverse", kTeleporter, Kind::Toggle},  {"tp_go_track", kTeleporter, Kind::Action}};
}

re::menu::Store settings_store(Settings& s) {
    re::menu::Store store;
    store.read = [&s](const char*, const char* key) -> std::optional<std::string> {
        const std::string v = read_value(s, key);
        return v.empty() ? std::nullopt : std::optional<std::string>(v);
    };
    store.write = [&s](const char*, const char* key, const std::string& value) { write_value(s, key, value); };
    return store;
}

re::menu::Hooks internal_menu_hooks() {
    re::menu::Hooks h;
    h.label = [](std::string_view id) { return internal_menu_label(id); };
    h.key_name = [](int vk) { return key_name(vk); };
    h.key_code = [](std::string_view name) {
        const int vk = parse_key_name(std::string(name));
        return vk > 0 ? vk : (name == "None" ? 0 : -1);
    };
    return h;
}

}  // namespace nfsu
