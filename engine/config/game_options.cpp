#include "config/game_options.h"

#include <cstdlib>
#include <cstring>

namespace nfsu {
namespace {

#define NFSU_VOLUMES "0|1|2|3|4|5|6|7|8|9|10"

// Belegungsschlüssel in der Reihenfolge des Bildschirms PC_keyboard_config.fng. Die HUD-Taste fehlt dort
// (das Feld liegt außerhalb des Bilds), deshalb hat sie keinen Schlüssel.
struct BindingKey {
    const char* key;
    GameAction action;
};
constexpr BindingKey kBindingKeys[] = {
    {"bind_steer_left", GameAction::Left},     {"bind_steer_right", GameAction::Right},
    {"bind_throttle", GameAction::Throttle},   {"bind_brake", GameAction::Brake},
    {"bind_handbrake", GameAction::Handbrake}, {"bind_nitrous", GameAction::Nitrous},
    {"bind_shift_up", GameAction::ShiftUp},    {"bind_shift_down", GameAction::ShiftDown},
    {"bind_look_back", GameAction::LookBack},  {"bind_camera", GameAction::Camera},
    {"bind_reset", GameAction::Respot},        {"bind_pause", GameAction::Pause},
    {"bind_clutch", GameAction::Clutch},
};

constexpr const char* kVolumeKeys[kVolumeCount] = {"volume_master", "volume_speech", "volume_music",
                                                   "volume_sfx",    "volume_car",    "volume_tire"};
constexpr const char* kSplitTimes[] = {"leader", "record", "best", "last", "off"};  // SplitTimeMode 0..4
constexpr const char* kCameras[3] = {"far", "close", "bumper"};

struct SwitchKey {
    const char* key;
    bool GameOptions::* value;
};
constexpr SwitchKey kSwitchKeys[] = {
    {"stability_control", &GameOptions::stability_control},
    {"shift_assist", &GameOptions::shift_assist},
    {"vibration", &GameOptions::vibration},
    {"drag_cameras", &GameOptions::drag_cameras},
    {"drag_track_line", &GameOptions::drag_track_line},
    {"hud_gauges", &GameOptions::hud_gauges},
    {"hud_position", &GameOptions::hud_position},
    {"hud_leader_board", &GameOptions::hud_leader_board},
    {"hud_lap_info", &GameOptions::hud_lap_info},
    {"hud_score", &GameOptions::hud_score},
    {"hud_mirror", &GameOptions::hud_mirror},
};

bool one_of(const char* choices, const std::string& value) {
    const std::string list = std::string("|") + choices + "|";
    return !value.empty() && value.find('|') == std::string::npos && list.find("|" + value + "|") != std::string::npos;
}

}  // namespace

const std::vector<OptionField>& option_fields() {
    static const std::vector<OptionField> fields = {
        {"volume_master", "Volume", NFSU_VOLUMES},
        {"volume_speech", "Speech and movie volume", NFSU_VOLUMES},
        {"volume_music", "Music volume", NFSU_VOLUMES},
        {"volume_sfx", "Sound effects volume", NFSU_VOLUMES},
        {"volume_car", "Car volume", NFSU_VOLUMES},
        {"volume_tire", "Tire volume", NFSU_VOLUMES},
        {"trax_play", "EA Trax play mode", "sequential|random"},
        {"transmission", "Transmission", "auto|manual"},
        {"stability_control", "Stability control", "on|off"},
        {"shift_assist", "Shift assist (drag)", "on|off"},
        {"vibration", "Vibration and force feedback", "on|off"},
        {"speed_units", "Speedometer units", "kmh|mph"},
        {"track_map", "Track map", "3d|2d|off"},
        {"drive_camera", "Drive camera", "far|close|bumper"},
        {"jump_camera", "Jump camera", "0|64|128|192|255"},
        {"drag_cameras", "Drag cameras", "on|off"},
        {"drag_track_line", "Track line (drag)", "on|off"},
        {"hud_gauges", "HUD gauges", "on|off"},
        {"hud_position", "HUD position", "on|off"},
        {"hud_leader_board", "HUD leader board", "on|off"},
        {"hud_lap_info", "HUD lap info", "on|off"},
        {"hud_split_time", "HUD split time", "leader|record|best|last|off"},
        {"hud_score", "HUD score", "on|off"},
        {"hud_mirror", "Rearview mirror (bumper camera)", "on|off"},
        {"bind_steer_left", "Steering (left)", ""},
        {"bind_steer_right", "Steering (right)", ""},
        {"bind_throttle", "Throttle", ""},
        {"bind_brake", "Brake/Reverse", ""},
        {"bind_handbrake", "E-brake", ""},
        {"bind_nitrous", "Nitrous boost", ""},
        {"bind_shift_up", "Shift up", ""},
        {"bind_shift_down", "Shift down", ""},
        {"bind_look_back", "Look back", ""},
        {"bind_camera", "Camera change", ""},
        {"bind_reset", "Reset car", ""},
        {"bind_pause", "Pause game", ""},
        {"bind_clutch", "Clutch (drag, without shift assist)", ""},
        {"bind_menu", "Internal menu (in game)", ""},
    };
    return fields;
}

bool set_binding_key(GameOptions& o, const std::string& key, int slot, int virtual_key) {
    // Eine Taste tut nie zwei Dinge: Die Menütaste nimmt sie den Aktionen des Spiels weg, eine Aktion darf nicht auf
    // die Menütaste (sonst stünde man ohne Menü da).
    if (key == "bind_menu") {
        if (virtual_key != 0)
            for (ActionBinding& a : o.bindings.action)
                for (int& k : a.keys)
                    if (k == virtual_key) k = 0;
        o.menu_key.keys[slot != 0 ? 1 : 0] = virtual_key;
        return true;
    }
    for (const BindingKey& b : kBindingKeys)
        if (key == b.key) {
            if (virtual_key != 0 && (o.menu_key.keys[0] == virtual_key || o.menu_key.keys[1] == virtual_key))
                return false;
            o.bindings.bind_key(b.action, slot, virtual_key);
            return true;
        }
    return false;
}

int binding_key(const GameOptions& o, const std::string& key, int slot) {
    if (key == "bind_menu") return o.menu_key.keys[slot != 0 ? 1 : 0];
    for (const BindingKey& b : kBindingKeys)
        if (key == b.key) return o.bindings[b.action].keys[slot != 0 ? 1 : 0];
    return 0;
}

const OptionField* find_option_field(const std::string& key) {
    for (const OptionField& f : option_fields())
        if (key == f.key) return &f;
    return nullptr;
}

std::string option_value(const GameOptions& o, const std::string& key) {
    for (size_t i = 0; i < kVolumeCount; ++i)
        if (key == kVolumeKeys[i]) return std::to_string(o.volume[i]);
    for (const BindingKey& b : kBindingKeys)
        if (key == b.key) return format_binding(o.bindings[b.action]);
    if (key == "bind_menu") return format_binding(o.menu_key);
    if (key == "trax_play") return o.songs.random ? "random" : "sequential";
    if (key == kSongsKey) return format_songs(o.songs);
    if (key == "transmission") return o.manual_transmission ? "manual" : "auto";
    if (key == "speed_units") return o.speed_in_mph ? "mph" : "kmh";
    if (key == "track_map")
        return o.track_map == TrackMapMode::TwoD ? "2d" : o.track_map == TrackMapMode::Off ? "off" : "3d";
    if (key == "drive_camera") return kCameras[o.drive_camera >= 0 && o.drive_camera < 3 ? o.drive_camera : 0];
    if (key == "jump_camera") return std::to_string(o.jump_camera);
    if (key == "hud_split_time") return kSplitTimes[size_t(o.split_time)];
    for (const SwitchKey& k : kSwitchKeys)
        if (key == k.key) return o.*k.value ? "on" : "off";
    return {};
}

bool set_option(GameOptions& o, const std::string& key, const std::string& value) {
    if (key == kSongsKey) return parse_songs(value, o.songs);
    const OptionField* field = find_option_field(key);
    if (!field) return false;
    if (!*field->choices) {
        for (const BindingKey& b : kBindingKeys)
            if (key == b.key) return parse_binding(value, o.bindings[b.action]);
        if (key == "bind_menu") return parse_binding(value, o.menu_key);
        return false;
    }
    if (!one_of(field->choices, value)) return false;
    for (size_t i = 0; i < kVolumeCount; ++i)
        if (key == kVolumeKeys[i]) o.volume[i] = std::atoi(value.c_str());
    if (key == "trax_play") o.songs.random = value == "random";
    if (key == "transmission") o.manual_transmission = value == "manual";
    if (key == "speed_units") o.speed_in_mph = value == "mph";
    if (key == "track_map")
        o.track_map = value == "2d" ? TrackMapMode::TwoD : value == "off" ? TrackMapMode::Off : TrackMapMode::ThreeD;
    if (key == "drive_camera") o.drive_camera = value == "close" ? 1 : value == "bumper" ? 2 : 0;
    if (key == "jump_camera") o.jump_camera = std::atoi(value.c_str());
    if (key == "hud_split_time")
        for (int i = 0; i <= int(SplitTimeMode::Off); ++i)
            if (value == kSplitTimes[i]) o.split_time = SplitTimeMode(i);
    for (const SwitchKey& k : kSwitchKeys)
        if (key == k.key) o.*k.value = value == "on";
    return true;
}

}  // namespace nfsu
