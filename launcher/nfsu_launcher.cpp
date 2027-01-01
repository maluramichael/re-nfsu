#include "nfsu_launcher.h"

#include <algorithm>
#include <cstdlib>

#include "config/bindings.h"
#include "config/game_folder.h"
#include "config/settings.h"
#include "core/language.h"
#include "nfsu_version.h"
#include "re/launcher/performance.h"
#include "re/utf8.h"
#include "validation/inventory.h"

extern const unsigned char nfsu_title[], nfsu_lettering[], nfsu_spine[], nfsu_icon[];
extern const unsigned int nfsu_title_size, nfsu_lettering_size, nfsu_spine_size, nfsu_icon_size;

namespace nfsu::launcher {

using namespace re::launcher;
namespace ui = re::launcher::ui;

namespace {

constexpr const char* kSeparator = ", ";  // of a binding in nfsu.ini: "Up, Num 8, Joy Y-"

// launcher.ini is UTF-8. Earlier launchers wrote it in the ANSI code page of Windows: a folder with an umlaut from
// there is no valid UTF-8.
std::string utf8_or_ansi(const std::string& bytes) {
    char32_t c = 0;
    for (size_t at = 0; re::next_code_point(bytes, &at, &c);)
        if (c == 0xFFFD) return from_ansi(bytes);
    return bytes;
}

// The value of one key of nfsu.ini as the engine reads the file: invalid values and missing keys give the default,
// the last line wins, "#" and ";" start a comment.
std::string engine_value(const std::string& text, const std::string& key) {
    Settings settings;
    parse_settings(text, settings);
    IniFile read;
    read.parse(format_settings(settings));
    return read.get("", key).value_or("");
}

struct Binding {
    std::string first, second, joy;
};

// "Up, None, Joy Y-" as format_binding writes it.
Binding split_binding(const std::string& value) {
    Binding b;
    const size_t a = value.find(kSeparator);
    const size_t c = a == std::string::npos ? a : value.find(kSeparator, a + 2);
    if (c == std::string::npos) return b;
    b.first = value.substr(0, a);
    b.second = value.substr(a + 2, c - a - 2);
    b.joy = value.substr(c + 2);
    return b;
}

std::string joined_keys(const Binding& b) {
    std::string out;
    for (const std::string& key : {b.first, b.second})
        if (!key.empty() && key != "None") out += (out.empty() ? "" : kSeparator) + key;
    return out;
}

std::vector<std::string> bindable_key_names() {
    std::vector<std::string> names;
    for (int vk = 1; vk <= 0xfe; ++vk)
        if (is_bindable_key(vk)) names.push_back(nfsu::key_name(vk));
    return names;
}

std::vector<Choice> joystick_choices() {
    std::vector<Choice> out = {{"None", "None"}};
    const auto add = [&](JoyInput::Kind kind, int count) {
        for (int i = 0; i < count; ++i) out.push_back({joy_name({kind, i}), joy_name({kind, i})});
    };
    add(JoyInput::Kind::Button, 32);
    add(JoyInput::Kind::AxisMinus, 6);
    add(JoyInput::Kind::AxisPlus, 6);
    add(JoyInput::Kind::Pov, 4);
    return out;
}

std::string camera_problem(const re::launcher::Model&, const std::string& value) {
    size_t numbers = 0;
    for (size_t at = 0; at <= value.size(); ++numbers) {
        const size_t end = std::min(value.find(',', at), value.size());
        const std::string part = trim(value.substr(at, end - at));
        char* last = nullptr;
        std::strtod(part.c_str(), &last);
        if (part.empty() || *last) return value.empty() ? "" : "Camera: five numbers with a point, x,y,z,yaw,pitch.";
        at = end + 1;
    }
    return numbers == 5 || value.empty() ? "" : "Camera: five numbers with a point, x,y,z,yaw,pitch.";
}

// Names as in frontend/menu_input.h, parse_menu_key; "pause" holds a race, "escape" leaves it.
std::string menu_keys_problem(const re::launcher::Model&, const std::string& value) {
    static const char* const names[] = {"up",   "down",      "left",   "right", "accept", "enter",
                                        "back", "customize", "delete", "quit",  "escape", "pause"};
    for (size_t at = 0; at < value.size();) {
        const size_t end = std::min(value.find(',', at), value.size());
        const std::string key = value.substr(at, end - at);
        at = end + 1;
        const bool typed = key.compare(0, 5, "type:") == 0 && key.size() > 5;
        const bool captured = key.compare(0, 4, "key:") == 0 && parse_key_name(key.substr(4));
        if (!key.empty() && !typed && !captured &&
            std::find(std::begin(names), std::end(names), key) == std::end(names))
            return "Menu keys: up, down, left, right, accept, back, customize, delete, quit, escape, pause, "
                   "type:<text> or key:<name>, separated by commas.";
    }
    return "";
}

std::string track_problem(const re::launcher::Model&, const std::string& value) {
    const bool number =
        !value.empty() && value.size() <= 4 && value.find_first_not_of("0123456789") == std::string::npos;
    return value.empty() || (number && std::atoi(value.c_str()) >= 1) ? "" : "Track: a number from 1 to 9999.";
}

std::string window_size_problem(const re::launcher::Model&, const std::string& value) {
    int width = 0, height = 0;
    if (value.empty() || (parse_size(value, &width, &height) && (width == 0 || height >= 240)) || value == "0x0")
        return "";
    return "Window size: choose Automatic or enter at least 320 x 240.";
}

// The workshop switches that "Play" would add, for the line on the start page.
std::string added_switches(const re::launcher::Model& model) {
    std::string out;
    for (const Control& c : model.controls())
        if (c.page == "workshop" && c.has_arg && (c.kind == Kind::Check ? c.checked() : !c.value.empty()))
            out += " " + c.id;
    return out;
}

// A control of one key of nfsu.ini, and the engine's default for it.
Control& game_key(Control& c) {
    return c.stored("game", "", c.id);
}

std::string engine_default(const std::string& key) {
    return engine_value(format_settings(Settings{}), key);
}

Control& preset(Control& c) {
    return c.with_default(engine_default(c.ini[0].key));
}

bool as_switches(const re::launcher::Model& m) {
    return m.checked("display_as_switches");
}

void declare_box(re::launcher::Model& model) {
    model.add("", Kind::Path, "game_dir", "Game folder").stored("own", "", "game_dir").as_switch("-data");
    model.add("", Kind::Message, "workshop_note", "Workshop").shown_when([](const re::launcher::Model& m) {
        return !added_switches(m).empty();
    });
}

Control& game_choice(re::launcher::Model& model, const char* key, const char* label, std::vector<Choice> choices) {
    return preset(game_key(model.add("game", Kind::Choice, key, label)).with_choices(std::move(choices)));
}

void declare_driving(re::launcher::Model& model) {
    const auto choice = [&](const char* key, const char* label, std::vector<Choice> choices) -> Control& {
        return game_choice(model, key, label, std::move(choices));
    };
    choice("transmission", "Transmission", {{"auto", "Automatic"}, {"manual", "Manual"}}).in_group("Driving");
    preset(game_key(model.add("game", Kind::Check, "stability_control", "Stability control")).with_words("on", "off"))
        .with_help("Off: the car slides more easily, for power slides.")
        .in_group("Driving");
    preset(game_key(model.add("game", Kind::Check, "shift_assist", "Shift assist (drag)")).with_words("on", "off"))
        .with_help("Off: gears only go in with the clutch key pressed.")
        .in_group("Driving");
    preset(game_key(model.add("game", Kind::Check, "drag_damage", "Damage (drag)")).with_words("on", "off"))
        .with_help("Off: the windows stay whole when a car is totaled. The race ends all the same.")
        .in_group("Driving");
    preset(game_key(model.add("game", Kind::Check, "drag_dark_lamps", "Broken lamps go dark (drag)"))
               .with_words("on", "off"))
        .with_help("In the original the smashed lamps of a totaled car glow on.")
        .in_group("Driving");
    preset(
        game_key(model.add("game", Kind::Check, "vibration", "Vibration and force feedback")).with_words("on", "off"))
        .with_help("A pad shakes, a wheel pushes back: rough road, puddles, crashes.")
        .in_group("Driving");
    choice("speed_units", "Speedometer units", {{"kmh", "km/h"}, {"mph", "mph"}}).in_group("Driving");
    choice("drive_camera", "Drive camera", {{"far", "Far"}, {"close", "Close"}, {"bumper", "Bumper"}})
        .in_group("Driving");
    choice("jump_camera", "Jump camera", {{"0", "0"}, {"64", "64"}, {"128", "128"}, {"192", "192"}, {"255", "255"}})
        .in_group("Driving");
    preset(game_key(model.add("game", Kind::Check, "drag_cameras", "Drag cameras")).with_words("on", "off"))
        .with_help("Film cameras on the drag tracks 14th and Vine. In the original they can be chosen but never run.")
        .in_group("Driving");
}

void declare_on_screen(re::launcher::Model& model) {
    game_choice(model, "track_map", "Track map", {{"3d", "3D"}, {"2d", "2D"}, {"off", "Off"}}).in_group("On screen");
    game_choice(model, "hud_split_time", "HUD split time",
                {{"leader", "Race leader"},
                 {"record", "Lap record"},
                 {"best", "Best lap"},
                 {"last", "Last lap"},
                 {"off", "Off"}})
        .in_group("On screen");
    preset(game_key(model.add("game", Kind::Check, "drag_track_line", "Track line (drag)")).with_words("on", "off"))
        .with_help("A line from start to finish with the cars on it. The original draws it beside the screen.")
        .in_group("On screen");
    const std::pair<const char*, const char*> hud[] = {{"hud_gauges", "HUD gauges"},
                                                       {"hud_position", "HUD position"},
                                                       {"hud_leader_board", "HUD leader board"},
                                                       {"hud_lap_info", "HUD lap info"},
                                                       {"hud_score", "HUD score"},
                                                       {"hud_mirror", "Rearview mirror (bumper camera)"}};
    for (const auto& h : hud)
        preset(game_key(model.add("game", Kind::Check, h.first, h.second)).with_words("on", "off"))
            .in_group("On screen");
}

void declare_game(re::launcher::Model& model) {
    model.add_page("game", "Game");
    preset(game_key(model.add("game", Kind::Check, "skip_intro", "Skip intro movies")))
        .with_help("Only the movies before the main menu. Story movies still play in the career.")
        .as_flag({"-skipintro"}, {"-intro"})
        .passed_when(as_switches);
    preset(
        game_key(model.add("game", Kind::Check, "traffic", "Traffic as in the original")).with_words("original", "off"))
        .with_help("Other cars on the roads. Each event has its own traffic level, drift has none.");
    preset(game_key(model.add("game", Kind::Check, "multi_track", "Quick race with several tracks")))
        .with_help("One more mode in Quick Race: 3 to 8 tracks in a row, with points for every race.");
    preset(game_key(model.add("game", Kind::Check, "cheats", "Teleporter for testers")))
        .with_help("Adds a Teleporter tab to the F10 menu that starts every track and career event.");
    const auto choice = [&](const char* key, const char* label, std::vector<Choice> choices) -> Control& {
        return preset(game_key(model.add("game", Kind::Choice, key, label)).with_choices(std::move(choices)));
    };
    std::vector<Choice> languages = {{"auto", "As the copy"}};
    for (const GameLanguage& l : game_languages()) languages.push_back({l.name, l.name});
    choice("language", "Language", std::move(languages))
        .with_help("Menus, race texts, speech and movies, as far as the copy has them.")
        .as_switch("-language")
        .passed_when(as_switches);
    choice("street_props", "Street props",
           {{"original", "Fall over, as in the original"}, {"return", "Stand again after 2 seconds"}, {"off", "Off"}})
        .with_help("Signs, bins and barriers a car can knock over. Off: cars drive through them.")
        .as_switch("-street-props")
        .passed_when(as_switches);
    preset(game_key(model.add("game", Kind::Check, "start_scene", "Start scene")))
        .with_help("The camera ride before the countdown, while the cars roll to the line. Enter skips it.")
        .as_flag({"-start-scene", "on"}, {"-start-scene", "off"})
        .passed_when(as_switches);
    declare_driving(model);
    declare_on_screen(model);
}

void declare_online(re::launcher::Model& model) {
    preset(game_key(model.add("game", Kind::Text, "lobby", "Lobby server")))
        .with_help("Server with the list of games for PLAY ONLINE. none: only the local network and addresses.")
        .with_check([](const re::launcher::Model&, const std::string& value) {
            return std::string(is_lobby_setting(value) ? "" : "Lobby server: a name like example.org:26191, or none.");
        })
        .as_switch("-lobby")
        .passed_when(as_switches)
        .in_group("Online");
}

void declare_window_size(re::launcher::Model& model) {
    Control& size = model.add("picture", Kind::Choice, "size", "Window size");
    size.stored_size("game", "", "width", "height")
        .with_default("0x0")
        .with_help("Automatic: the largest multiple of 640x480 that fits. The game writes mode and size back.")
        .with_check(window_size_problem)
        .as_switch("-res")
        .passed_when(as_switches);
    size.arg.none = "0x0";
    size.editable = true;
    size.choices = {{"0x0", "Automatic"}};
    for (const char* s : {"640x480", "800x600", "1024x768", "1280x720", "1280x960", "1600x900", "1600x1200",
                          "1920x1080", "2560x1440", "3840x2160"})
        size.choices.push_back({s, s});
}

void declare_details(re::launcher::Model& model);

void declare_picture(re::launcher::Model& model) {
    model.add_page("picture", "Picture");
    preset(game_key(model.add("picture", Kind::Choice, "window", "Window mode"))
               .with_choices({{"windowed", "Window"},
                              {"borderless", "Borderless fullscreen"},
                              {"exclusive", "Exclusive fullscreen"}}))
        .as_switch("-window")
        .passed_when(as_switches);
    preset(game_key(model.add("picture", Kind::Choice, "fullscreen", "Alt+Enter switches to"))
               .with_choices({{"borderless", "Borderless fullscreen"}, {"exclusive", "Exclusive fullscreen"}}))
        .disabled_when(
            [](const re::launcher::Model& m) { return m.value("window") == "windowed" ? "" : "Only in window mode."; });
    declare_window_size(model);
    preset(game_key(model.add("picture", Kind::Check, "integer", "Whole-number scaling")))
        .with_help("Sharp pixels in the interface.")
        .as_flag({"-integer", "1"}, {"-integer", "0"})
        .passed_when(as_switches);
    preset(game_key(model.add("picture", Kind::Choice, "borders", "Borders around menu"))
               .with_choices({{"blur", "Blurred"}, {"black", "Black"}}))
        .as_switch("-borders")
        .passed_when(as_switches);
    preset(game_key(model.add("picture", Kind::Check, "vsync", "VSync")))
        .with_help("Wait for the screen between frames. Off shows frames as fast as they are drawn.");
    const render::BuiltBackends built = render::built_backends();
    std::vector<Choice> renderer_choices;
    for (const render::Backend backend : built)
        renderer_choices.push_back({render::backend_name(backend), render::backend_label(backend)});
    if (renderer_choices.empty()) renderer_choices.push_back({"opengl", "OpenGL"});
    Control& renderer =
        game_key(model.add("picture", Kind::Choice, "renderer", "Renderer*")).with_choices(std::move(renderer_choices));
    renderer.with_default(render::backend_name(built.count > 0 ? built.data[0] : render::default_backend()))
        .with_help(
            "Renderer. The game must be restarted after a change. OpenGL needs a graphics card with version 3.3 or "
            "newer.")
        .as_switch("-renderer")
        .passed_when(as_switches);
    if (built.count <= 1)
        renderer.disabled_when(
            [](const re::launcher::Model&) { return "Only one renderer is available in this build."; });
    preset(game_key(model.add("picture", Kind::Choice, "look", "Look"))
               .with_choices({{"original", "Original"}, {"enhanced", "Enhanced"}}))
        .with_help("Enhanced: smooth edges, sharper roads and reflections. For newer graphics cards.")
        .as_switch("-look")
        .passed_when(as_switches);
    preset(game_key(model.add("picture", Kind::Choice, "reflections", "Reflections in water and mirror"))
               .with_choices({{"screen", "Grow with the screen"}, {"original", "Original size"}}))
        .with_help("Grow with the screen: as fine on a large screen as the original at 640 x 480.")
        .as_switch("-reflections")
        .passed_when(as_switches);
    preset(game_key(model.add("picture", Kind::Choice, "gamma", "Gamma"))
               .with_choices({{"original", "Original"}, {"console", "Console"}}))
        .with_help("Console: darker shadows, as the Xbox 360 shows its picture.")
        .as_switch("-gamma")
        .passed_when(as_switches);
    re::launcher::add_performance_display(model, "picture", "game", "");
    declare_details(model);
}

// The rows of "Customize Display Settings" in the game, in its order and with its names.
void declare_details(re::launcher::Model& model) {
    const auto choice = [&](const char* key, const char* label, std::vector<Choice> choices) -> Control& {
        return preset(game_key(model.add("picture", Kind::Choice, key, label)).with_choices(std::move(choices)));
    };
    const auto check = [&](const char* key, const char* label) -> Control& {
        return preset(game_key(model.add("picture", Kind::Check, key, label)).with_words("on", "off"));
    };
    choice("gfx_car_reflection", "Car reflection update rate",
           {{"0", "Off"}, {"1", "One side per frame"}, {"2", "Three sides per frame"}, {"3", "All sides"}})
        .in_group("Cars");
    check("gfx_world_env_map", "Car reflection detail").with_help("The city shows in the paint.").in_group("Cars");
    choice("gfx_car_shadow", "Car shadow", {{"0", "Off"}, {"1", "Simple"}, {"2", "With soft outline"}})
        .in_group("Cars");
    check("gfx_headlights", "Car headlight").in_group("Cars");
    check("gfx_car_geometry", "Car geometry detail").in_group("Cars");
    check("gfx_crowds", "Crowds").in_group("World");
    choice("gfx_world_detail", "World detail", {{"1", "Low"}, {"2", "Medium"}, {"3", "High"}}).in_group("World");
    choice("gfx_road_reflection", "Road reflection detail",
           {{"off", "Off"}, {"world", "World"}, {"world+cars", "World and cars"}})
        .in_group("World");
    check("gfx_light_trails", "Light trails").in_group("Effects");
    check("gfx_light_glow", "Light glow").in_group("Effects");
    check("gfx_texture_animation", "Animated texture").in_group("Effects");
    check("gfx_particles", "Particle system").in_group("Effects");
    check("gfx_motion_blur", "Motion blur").in_group("Effects");
}

void declare_sound(re::launcher::Model& model) {
    model.add_page("sound", "Sound");
    const std::pair<const char*, const char*> volumes[] = {
        {"volume_master", "Volume"}, {"volume_speech", "Speech and movies"},
        {"volume_music", "Music"},   {"volume_sfx", "Sound effects"},
        {"volume_car", "Car"},       {"volume_tire", "Tires"}};
    for (const auto& v : volumes) {
        Control& c = game_key(model.add("sound", Kind::Slider, v.first, v.second)).with_range(0, 10, 1);
        c.whole = true;
        preset(c);
    }
    Control& music = preset(game_key(model.add("sound", Kind::Path, kMusicFolderKey, "Music folder")));
    music.path_kind = re::launcher::PathKind::Folder;
    music.with_help("Own MP3s in random order instead of the songs of the game. Empty: the songs of the game.")
        .as_switch("-music-folder")
        .passed_when(as_switches);
    preset(game_key(model.add("sound", Kind::Text, kOwnSongsKey, "Songs of the music folder")))
        .with_help(
            "off, menu or race and the file name, with | between them. Easier in the game: OPTIONS, EA GAMES TRAX.")
        .with_check([](const re::launcher::Model&, const std::string& value) {
            OwnSongModes modes;
            return parse_own_songs(value, modes) ? "" : "Each entry needs off, menu, race or all and a file name.";
        });
    preset(game_key(model.add("sound", Kind::Choice, "trax_play", "EA Trax play mode"))
               .with_choices({{"sequential", "Sequential"}, {"random", "Random"}}));
    preset(game_key(model.add("sound", Kind::Text, kSongsKey, "EA Trax songs")))
        .with_help("Song number and off, menu, race or all, in play order. Easier in the game: OPTIONS, EA GAMES TRAX.")
        .with_check([](const re::launcher::Model&, const std::string& value) {
            SongList list;
            return parse_songs(value, list) ? "" : "Needs all 26 songs once, each with off, menu, race or all.";
        });
}

// Control of the wheel or gamepad input beside the keys of a binding: "joy_throttle", "joy2_throttle" for player 2.
std::string joystick_control(const std::string& binding_key) {
    return "joy" + binding_key.substr(4);
}

// Each action has two keys (captured) and one input of a wheel or gamepad, all three in one key of nfsu.ini.
void declare_controls(re::launcher::Model& model, const char* page, const std::string& prefix) {
    const std::vector<std::string> names = bindable_key_names();
    std::vector<std::pair<std::string, std::string>> actions;  // key, label
    for (const OptionField& f : option_fields())
        if (is_binding_key(f.key) && std::string(f.key).compare(0, prefix.size(), prefix) == 0)
            actions.emplace_back(f.key, f.label);
    for (const auto& a : actions) {
        Control& c = game_key(model.add(page, Kind::Keys, a.first, a.second)).in_group("Keys");
        c.separator = kSeparator;
        c.max_keys = 2;
        c.key_names = names;
        c.key_set = page;
        c.with_default(joined_keys(split_binding(engine_default(a.first))));
    }
    for (const auto& a : actions)
        model.add(page, Kind::Choice, joystick_control(a.first), a.second)
            .stored("game", "", a.first)
            .in_group("Wheel and gamepad")
            .with_choices(joystick_choices())
            .with_default(split_binding(engine_default(a.first)).joy);
}

void declare_controls(re::launcher::Model& model) {
    model.add_page("controls", "Controls");
    declare_controls(model, "controls", "bind_");
    model.add_page("controls2", "Player 2");
    declare_controls(model, "controls2", "bind2_");
    model.find("bind2_steer_left")
        ->with_help("Split screen only. A key that player 1 has too belongs to player 2 there.");
}

// Start switches. Remembered ones go to launcher.ini, one_time_switches() count for the next start only.
struct Workshop {
    re::launcher::Model& model;
    const char* group;

    Control& add(Kind kind, const char* name, const char* label) const {
        Control& c = model.add("workshop", kind, name, label).in_group(group);
        const std::vector<const char*>& once = one_time_switches();
        if (std::none_of(once.begin(), once.end(), [&](const char* s) { return std::string(s) == name; }))
            c.stored("own", "", name + 1);
        return kind == Kind::Check ? c.as_flag({name}) : c.as_switch(name);
    }
    Control& choice(const char* name, const char* label, std::vector<Choice> choices) const {
        choices.insert(choices.begin(), {"", "(Default)"});
        return add(Kind::Choice, name, label).with_choices(std::move(choices));
    }
    Control& whole(const char* name, const char* label, std::pair<int, int> range) const {
        Control& c = add(Kind::Number, name, label).with_range(range.first, range.second, 1);
        c.whole = true;
        return c;
    }
    Control& decimal(const char* name, const char* label, std::pair<double, double> range) const {
        Control& c =
            add(Kind::Number, name, label).with_range(range.first, range.second, range.second <= 1 ? 0.001 : 0.5);
        c.whole = false;
        return c;
    }
    Control& path(const char* name, const char* label, PathKind kind) const {
        Control& c = add(Kind::Path, name, label);
        c.path_kind = kind;
        return c;
    }
};

void declare_direct_start(re::launcher::Model& model) {
    const Workshop w{model, "Direct start"};
    w.choice("-mode", "Mode", {{"menu", "Menu"}, {"race", "Race"}, {"track", "City viewer"}, {"car", "Car viewer"}});
    Control& track = w.choice("-track", "Track", {});
    track.editable = true;
    track.with_check(track_problem);
    w.choice("-car", "Car", {}).editable = true;
    w.choice("-car2", "Second player's car (split screen)", {}).editable = true;
    w.choice("-event", "Event",
             {{"circuit", "Circuit"},
              {"sprint", "Sprint"},
              {"knockout", "Knockout"},
              {"freerun", "Free run"},
              {"drag", "Drag"},
              {"drift", "Drift"}});
    w.whole("-laps", "Laps", {1, 99});
    w.choice("-opponents", "Opponents", {{"0", "0"}, {"1", "1"}, {"2", "2"}, {"3", "3"}});
    w.choice("-difficulty", "Difficulty", {{"0", "Easy"}, {"1", "Medium"}, {"2", "Hard"}});
    w.choice("-tune", "Tuning", {{"0", "0"}, {"1", "1"}, {"2", "2"}, {"3", "3"}});
    w.choice("-traffic", "Traffic", {{"0", "None"}, {"1", "Light"}, {"2", "Medium"}, {"3", "Heavy"}});
    w.add(Kind::Check, "-reverse", "Reverse");
    w.add(Kind::Text, "-paint", "Paint");
    w.add(Kind::Text, "-rim", "Rims");
    w.whole("-event-id", "Career event", {0, 255});
}

void declare_driving_and_view(re::launcher::Model& model) {
    const Workshop w{model, "Driving, sound, view"};
    w.add(Kind::Check, "-autodrive", "AI drives");
    w.add(Kind::Text, "-overcar", "Over-car").with_help("Power,grip as factors, for example 1.5,2.");
    w.add(Kind::Check, "-mute", "Mute");
    w.add(Kind::Check, "-debug", "Debug");
    w.add(Kind::Check, "-walls", "Show collision walls");
    w.decimal("-speed", "Time scale", {0.1, 20});
    w.add(Kind::Text, "-cam", "Camera").with_help("x,y,z,yaw,pitch").with_check(camera_problem);
    w.add(Kind::Text, "-keys", "Menu keys").with_help("up,accept,...").with_check(menu_keys_problem);
    w.add(Kind::Text, "-movie", "Movie");
    w.path("-career", "Save file", PathKind::SaveFile).filter = "Career|*.txt|All files|*.*";
    w.path("-profiles", "Profiles", PathKind::Folder);
}

void declare_net_race(re::launcher::Model& model) {
    const Workshop w{model, "Race between games"};
    w.whole("-net-host", "Host for players", {2, 4}).with_help("Waits until that many are there, then starts.");
    w.add(Kind::Text, "-net-join", "Join host").with_help("Address of the host, for example 192.0.2.16.");
    w.whole("-net-port", "Port", {1, 65535});
    w.add(Kind::Text, "-net-name", "Player name");
    w.add(Kind::Text, "-net-line", "Bad line").with_help("Delay in ms and percent lost, for example 100,2.");
}

void declare_test_runs(re::launcher::Model& model) {
    const Workshop w{model, "Test runs"};
    w.add(Kind::Check, "-background", "Background mode");
    model.add("workshop", Kind::Check, "display_as_switches", "Pass display and intro too")
        .in_group(w.group)
        .with_help("Background, screenshot, quit and turbo make the game ignore nfsu.ini.")
        .stored("own", "", "display_as_switches");
    w.path("-shot", "Screenshot to", PathKind::SaveFile).filter = "Picture|*.bmp";
    w.decimal("-shot-at", "Screenshot at second", {0, 86400});
    w.decimal("-quit", "Quit after seconds", {0.1, 86400});
    w.decimal("-fixed-dt", "Fixed time step", {0.001, 0.1});
    w.add(Kind::Check, "-turbo", "Turbo (no drawing)");
    w.add(Kind::Check, "-autopilot", "Autopilot");
    w.whole("-autopilot-from", "Autopilot from event", {0, 255});
    w.whole("-autopilot-to", "Autopilot to event", {0, 255});
    w.add(Kind::Check, "-showcase", "Showcase");
    w.path("-showcase-record", "Showcase video to", PathKind::SaveFile).filter = "Video|*.mp4";
    w.add(Kind::Text, "-showcase-window", "Showcase window").with_help("x,y,w,h");
    w.decimal("-showcase-speed", "Showcase speed", {0.5, 20});
    w.add(Kind::Check, "-showcase-sound", "Showcase sound");
    w.add(Kind::Check, "-showcase-hold", "Showcase hold");
    w.add(Kind::Check, "-showcase-nomusic", "Showcase without music");
}

}  // namespace

Info info() {
    return {"re-nfsu", "Need for Speed Underground", NFSU_VERSION, "NFSU", {"nfsu"}};
}

ui::Theme theme() {
    ui::Theme t;
    t.dark = ui::rgb(0x101626);
    t.light = ui::rgb(0xE6F6FF);
    t.main = ui::rgb(0x35C8FF);  // the neon of the icon
    t.on_main = ui::rgb(0x08131F);
    t.hot = ui::rgb(0xB4EBFF);
    t.table = ui::rgb(0x0A0D16);
    t.play = ui::rgb(0xC41E24);  // the red of the "re" badge
    t.on_play = ui::rgb(0xFFFFFF);
    ui::decode_png(nfsu_title, nfsu_title_size, &t.title);
    ui::decode_png(nfsu_lettering, nfsu_lettering_size, &t.lettering);
    ui::decode_png(nfsu_spine, nfsu_spine_size, &t.spine);
    ui::decode_png(nfsu_icon, nfsu_icon_size, &t.icon);
    t.name = "Need for Speed Underground";
    t.folder_hint = "Choose the folder with Global, Tracks and Cars.";
    t.piece_lines = {{"game", "Driving and HUD"},
                     {"picture", "Window and scaling"},
                     {"sound", "Volumes"},
                     {"controls", "Keys, wheel, pad"},
                     {"workshop", "Tests and direct start"}};
    return t;
}

const std::vector<const char*>& one_time_switches() {
    // -autopilot and -showcase* start a run instead of the game, -autopilot-from/-to alone make the engine refuse.
    static const std::vector<const char*> names = {"-background",      "-shot",
                                                   "-shot-at",         "-quit",
                                                   "-turbo",           "-autopilot",
                                                   "-autopilot-from",  "-autopilot-to",
                                                   "-showcase",        "-showcase-window",
                                                   "-showcase-speed",  "-showcase-sound",
                                                   "-showcase-hold",   "-showcase-nomusic",
                                                   "-showcase-record", "-net-host",
                                                   "-net-join"};
    return names;
}

std::string View::key_name(const ui::KeyInput& input) const {
    if (!input.code) return input.name;
    return is_bindable_key(input.code) ? nfsu::key_name(input.code) : std::string();
}

void Launcher::declare() {
    texts.language = "en";  // the labels of this game have no other language yet, a mix of two reads badly
    IniSpec game{"game", "nfsu.ini"};
    game.beside_only = true;  // the engine reads no other place
    IniSpec own{"own", "launcher.ini"};
    own.read_unattended = true;  // the game folder chosen before
    add_ini(game);               // first: the one -ini names
    add_ini(own);

    declare_box(model);
    declare_game(model);
    declare_online(model);
    // Tick box, reason, a complete example and the public page, all from anvil (docs/module-net.md "Match report").
    game_key(add_match_report("game", "nfsu", NFSU_VERSION, "circuit", "https://games.devnetik.de/match-report"))
        .as_flag({"-match-report", "on"}, {"-match-report", "off"})
        .passed_when(as_switches);
    declare_picture(model);
    declare_sound(model);
    declare_controls(model);
    // The Workshop mixes saved options and one-time switches. The latter have no INI binding.
    model.add_page("workshop", "Workshop");
    declare_direct_start(model);
    declare_driving_and_view(model);
    declare_net_race(model);
    declare_test_runs(model);
}

std::vector<std::string> Launcher::arguments() {
    std::vector<std::string> out = model.arguments();
    // "off" has no switch of its own: it is the traffic level 0, unless the workshop picks a level.
    if (model.checked("display_as_switches") && !model.checked("traffic") && model.value("-traffic").empty())
        out.insert(out.end(), {"-traffic", "0"});
    return out;
}

bool Launcher::launcher_switch(const std::string& name, const std::function<std::string()>& next) {
    if (name != "-config") return false;
    config_dir_ = next();
    return true;
}

std::string Launcher::ini_path(const IniSpec& spec) const {
    return config_dir_.empty() ? re::launcher::Launcher::ini_path(spec) : join_path(config_dir_, spec.file);
}

bool Launcher::ini_allowed(size_t index) const {
    return !config_dir_.empty() || re::launcher::Launcher::ini_allowed(index);
}

std::string Launcher::find_folder(const std::string& stored) {
    // The setup, the game's own entry and the folder of the program, shared with setup and engine.
    return find_game_folder(stored);
}

FolderState Launcher::check_folder(const std::string& folder) {
    FolderState base = re::launcher::Launcher::check_folder(folder);
    if (!base.ok) return base;
    const GameFolderCheck check = check_game_folder(folder);
    if (!check.ok)
        return {false, Severity::Error,
                tr("The game is not in this folder (%1 is missing or empty). Choose the folder of your installed "
                   "Need for Speed Underground.",
                   {check.missing})};
    return base;
}

std::optional<std::string> Launcher::read_value(const Control& control, const IniFile& ini, const IniRef& ref) {
    if (ref.ini != "game") {
        const std::optional<std::string> stored = ini.get(ref.section, ref.key);
        return stored ? std::optional(utf8_or_ansi(*stored)) : std::nullopt;
    }
    std::string value = engine_value(ini.text(), ref.key);
    if (ref.key == "renderer" && value == "auto") value = render::backend_name(render::default_backend());
    if (control.kind == Kind::Keys) return joined_keys(split_binding(value));
    if (is_binding_key(ref.key)) return split_binding(value).joy;
    return value;
}

bool Launcher::write_value(const Control& control, IniFile& ini, const std::string& ini_id) {
    const std::string& key = control.ini[0].key;
    if (ini_id == "game" && is_binding_key(key)) {
        std::vector<std::string> keys = key_list(model.value(key), kSeparator);
        keys.resize(2, "None");
        return ini.set("", key, keys[0] + kSeparator + keys[1] + kSeparator + model.value(joystick_control(key)));
    }
    // The default folder is not remembered, so the launcher follows a new setup.
    if (control.id == "game_dir" && control.value == find_game_folder())
        return !ini.get("", "game_dir") || ini.set("", "game_dir", "");
    return re::launcher::Launcher::write_value(control, ini, ini_id);
}

void Launcher::changed(const std::string&) {
    if (Control* note = model.find("workshop_note")) note->value = "Play adds:" + added_switches(model);
}

void Launcher::loaded() {
    changed("");
    Control* track = model.find("-track");
    Control* car = model.find("-car");
    Control* car2 = model.find("-car2");
    if (!track || !car || !car2) return;
    track->choices = car->choices = {{"", "(Default)"}};
    if (!folder_state().ok) return;
    const std::string game = folder();
    for (const std::string& t : validation::find_tracks(game)) track->choices.push_back({t, t});
    for (const std::string& c : validation::find_cars(game))
        if (!validation::is_part_library(c)) car->choices.push_back({c, c});
    car2->choices = car->choices;
    car2->choices.front().label = "(One player)";
}

}  // namespace nfsu::launcher
