#include "frontend/options_screens.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

// Die neun Knöpfe der Rubrikenwahl von oben nach unten mit ihrer Beschreibung (GetBlurbHashFromName 0x4d44d0) und
// der Rubrik (OptionsSelectorScreen::NotificationMessage 0x4d4610). CREDITS führt zu Credits.fng
// (credits_screen.h); EA Trax hat einen eigenen (trax_screen.h).
struct Entry {
    const char* object;
    uint32_t blurb;
    int category;  // OptionsCategory oder -1
};
constexpr Entry kEntries[] = {
    {"Audio", 0xbcbd65a2, int(OptionsCategory::Audio)},
    {"Camera", 0x57af6019, int(OptionsCategory::Camera)},
    {"Car", 0xf7015f66, int(OptionsCategory::Car)},
    {"Controller", 0x3105a734, int(OptionsCategory::Controller)},
    {"Display", 0xadb16706, int(OptionsCategory::Display)},
    {"EATrax", 0x5c5dbd35, -1},
    {"SavingOptions", 0xda207fff, int(OptionsCategory::SaveLoad)},
    {"Credits", 0x74b1a1fe, -1},
    {"GameTrailers", 0xb24c4236, int(OptionsCategory::Trailers)},
};
constexpr int kTrailersEntry = 8;
constexpr int kEntryCount = int(sizeof(kEntries) / sizeof(kEntries[0]));
constexpr uint32_t kGraphicsTitle = 0x90d06622;  // "GRAPHICS"
constexpr int kRowSlots = 10;                    // OptionName_1..10 in MU_Options_PC

// TRAILERS (0x4d3f30): the original has one row, NASCAR Thunder 2004 in the American version and SSX 3 in the others.
// It builds the file name in 0x4d5fb0. Here a trailer is offered when its file is in the player's copy.
struct Trailer {
    const char* file;
    uint32_t label;
};
constexpr Trailer kTrailers[] = {{"NASCAR", 0x817d507c}, {"intSSX", 0x34c9cc95}};

// Rubrikenwahl im Rennen (Handler 0x4c28c0: Rubrik 0 Audio bis 5 HUD). "Debug" (Rubrik 7) bleibt aus.
struct RaceEntry {
    const char* object;
    OptionsCategory category;
    const char* title;  // Sprachtext der Überschrift (0x4c0aa0)
};
constexpr RaceEntry kRaceEntries[] = {
    {"Audio", OptionsCategory::Audio, "MU_PAUSE_AUDIO"},
    {"Camera", OptionsCategory::Camera, "MU_PAUSE_CAMERA"},
    {"Car", OptionsCategory::Car, "MU_PAUSE_CAR"},
    {"Controller", OptionsCategory::Controller, "MU_PAUSE_CONTROLLER"},
    {"Display", OptionsCategory::Display, "MU_PAUSE_DISPLAY"},
    {"Hud", OptionsCategory::Hud, "MU_PAUSE_HUD"},
};
constexpr int kRaceEntryCount = int(sizeof(kRaceEntries) / sizeof(kRaceEntries[0]));

// Zeilen der Belegung in der Reihenfolge des Pakets (Objekte <name>_text, <name>_map, <name>_map_2).
struct ControlRow {
    const char* name;
    GameAction action;
};
constexpr ControlRow kControlRows[] = {
    {"Steering_L", GameAction::Left},   {"Steering_R", GameAction::Right},     {"Throttle", GameAction::Throttle},
    {"Brake", GameAction::Brake},       {"Ebrake", GameAction::Handbrake},     {"Nitro", GameAction::Nitrous},
    {"Shift_up", GameAction::ShiftUp},  {"Shift_down", GameAction::ShiftDown}, {"Lookback", GameAction::LookBack},
    {"Cam_change", GameAction::Camera}, {"Reset", GameAction::Respot},         {"Pause", GameAction::Pause},
};
constexpr int kControlCount = int(sizeof(kControlRows) / sizeof(kControlRows[0]));

// Die fünf Auflösungen aus PC_graphics.fng (Res_01..05), dazu drei heutige.
constexpr int kSizes[][2] = {{640, 480},   {800, 600},  {1024, 768},  {1280, 960},
                             {1280, 1024}, {1600, 900}, {1600, 1200}, {1920, 1080}};
constexpr int kSizeCount = int(sizeof(kSizes) / sizeof(kSizes[0]));

std::u16string text(const LanguageTable& language, uint32_t hash) {
    const std::u16string* s = language.find(hash);
    return s ? *s : std::u16string();
}

std::string numbered(const char* pattern, int n) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), pattern, n);
    return buf;
}

int step_in(int value, int step, int count) {
    return ((value + step) % count + count) % count;
}

void run(PackagePlayer& p, int object, const char* script_name) {
    if (object >= 0) p.run_script(object, feng_hash(script_name));
}

}  // namespace

void OptionsScreens::reset() {
    selected_ = 0;
    row_ = 0;
    capturing_ = false;
}

void OptionsScreens::find_trailers(const std::string& movie_folder) {
    trailers_.clear();
    for (size_t i = 0; i < sizeof(kTrailers) / sizeof(kTrailers[0]); ++i)
        if (file_exists(path_join(movie_folder, std::string(kTrailers[i].file) + ".mad"))) trailers_.push_back(i);
}

std::optional<std::string> OptionsScreens::take_trailer() {
    std::optional<std::string> t;
    t.swap(trailer_);
    return t;
}

void OptionsScreens::open_trailers() {
    selected_ = kTrailersEntry;
    category_ = OptionsCategory::Trailers;
    row_ = 0;
}

void OptionsScreens::set_options(const GameOptions& options) {
    settings().options = options;
    changes_.audio = changes_.songs = true;
}

bool OptionsScreens::available(int category) const {
    if (category == int(OptionsCategory::SaveLoad)) return saves_;
    if (category == int(OptionsCategory::Trailers)) return !trailers_.empty();
    return category >= 0;
}

std::optional<uint32_t> OptionsScreens::take_dialog() {
    std::optional<uint32_t> d;
    d.swap(dialog_);
    return d;
}

OptionsChanges OptionsScreens::take_changes() {
    const OptionsChanges c = changes_;
    changes_ = {};
    return c;
}

const char* OptionsScreens::package(Screen screen) const {
    if (screen == Screen::Options) return race_ ? "MU_PauseOptionsSelector.fng" : "MU_OptionsSelector_PC.fng";
    if (screen == Screen::OptionsTrax) return TraxScreen::kPackage;
    if (screen == Screen::OptionsHud) return HudSetupScreen::kPackage;
    if (screen == Screen::OptionsList) return race_ ? "MU_PauseOptions_PC.fng" : "MU_Options_PC.fng";
    return joypad_ ? "PC_joypad_config.fng" : "PC_keyboard_config.fng";
}

void OptionsScreens::setup(Screen screen, PackagePlayer& player, const LanguageTable& language) {
    if (screen == Screen::Options)
        setup_selector(player);
    else if (screen == Screen::OptionsList)
        setup_list(player, language);
    else if (screen == Screen::OptionsTrax) {
        trax_.open(player, language, settings().options.songs);
        changes_.preview = settings().options.songs.entries[0].song;
    } else if (screen == Screen::OptionsHud) {
        hud_setup_.open(player, language, settings().options);
    } else
        setup_controls(player), show_controls(player);
}

std::optional<Screen> OptionsScreens::press(Screen screen, MenuKey key, PackagePlayer& player,
                                            const LanguageTable& language) {
    if (screen == Screen::Options) return press_selector(key, player);
    if (screen == Screen::OptionsList) return press_list(key, player, language);
    if (screen == Screen::OptionsTrax) return press_trax(key, player, language);
    if (screen == Screen::OptionsHud) return press_hud_setup(key, player, language);
    return press_controls(key, player);
}

std::optional<Screen> OptionsScreens::press_trax(MenuKey key, PackagePlayer& player, const LanguageTable& language) {
    SongList& songs = settings().options.songs;
    if (key == MenuKey::Back) {
        changes_.save = changes_.songs = changes_.preview_end = true;
        changes_.preview.reset();
        return Screen::Options;
    }
    if (trax_.press(key, player, language, songs)) changes_.save = changes_.songs = true;
    if (key == MenuKey::Up || key == MenuKey::Down) changes_.preview = songs.entries[size_t(trax_.selected())].song;
    return std::nullopt;
}

std::optional<Screen> OptionsScreens::press_hud_setup(MenuKey key, PackagePlayer& player,
                                                      const LanguageTable& language) {
    if (key == MenuKey::Back) {
        changes_.save = true;
        return Screen::OptionsList;  // row_ is still "Setup Player HUD"
    }
    if (hud_setup_.press(key, player, language, settings().options)) changes_.save = true;
    return std::nullopt;
}

// ---- Mouse ----

std::optional<MenuKey> OptionsScreens::point(Screen screen, const MenuMouse& mouse, PackagePlayer& player,
                                             const LanguageTable& language) {
    if (screen == Screen::Options) return point_selector(mouse, player);
    if (screen == Screen::OptionsList) return point_list(mouse, player, language);
    if (screen == Screen::OptionsTrax) {
        bool picked = false;
        const std::optional<MenuKey> key = trax_.point(mouse, player, picked);
        if (picked) changes_.preview = settings().options.songs.entries[size_t(trax_.selected())].song;
        return key;
    }
    if (screen == Screen::OptionsHud) return hud_setup_.point(mouse, player);
    return point_controls(mouse, player);
}

std::optional<MenuKey> OptionsScreens::point_selector(const MenuMouse& mouse, PackagePlayer& player) {
    for (int i = 0; i < (race_ ? kRaceEntryCount : kEntryCount); ++i) {
        if (!mouse.over(player, race_ ? kRaceEntries[i].object : kEntries[i].object)) continue;
        if (i != selected_) select_entry(player, i);
        return mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
    }
    return std::nullopt;
}

// Targets of 0x4d1da0 (main menu) and 0x4c19e0 (pause): "option_buttonL_NN" is Left, "option_buttonR_NN" Right, both
// also for the sliders. A click on the track of a slider takes one step towards the pointer.
std::optional<MenuKey> OptionsScreens::point_list(const MenuMouse& mouse, PackagePlayer& player,
                                                  const LanguageTable& language) {
    const std::vector<Row> list = rows(language);
    for (int i = 0; i < int(list.size()); ++i) {
        const int n = i + 1;
        const Row& row = list[size_t(i)];
        const bool left = mouse.in_rect(player, numbered("option_buttonL_%02d", n));
        const bool right = mouse.in_rect(player, numbered("option_buttonR_%02d", n));
        if (!left && !right && !mouse.over(player, numbered("OptionName_%d", n))) continue;
        if (i != row_) focus_row(player, i);
        if (!mouse.clicked()) return std::nullopt;
        if (row.kind == Kind::Action || !row.available()) return MenuKey::Accept;
        if (left) return MenuKey::Left;
        if (right) return MenuKey::Right;
        if (row.kind == Kind::Choice || row.max <= 0) return std::nullopt;
        const std::string track =
            row.kind == Kind::Volume ? numbered("VolSliderBase_%d", n) : numbered("SliderBase_%d", row.slider);
        const std::optional<MenuRect> bar = mouse.rect(player, find_named(player, track));
        if (!bar || !bar->contains(mouse.pointer().x, mouse.pointer().y)) return std::nullopt;
        const float at = (mouse.pointer().x - bar->x0) / (bar->x1 - bar->x0) * float(row.max);
        return at > float(row.level) ? MenuKey::Right : MenuKey::Left;
    }
    return std::nullopt;
}

// The texts of the keys can be as short as "-", so each has a field as high as the row pitch (20) around its place.
std::optional<MenuKey> OptionsScreens::point_controls(const MenuMouse& mouse, PackagePlayer& player) {
    if (capturing_) return std::nullopt;
    if (mouse.over(player, joypad_ ? "keyboard_text" : "joypad_text")) {
        if (!mouse.clicked()) return std::nullopt;
        row_ = -1;
        return MenuKey::Right;
    }
    for (int i = 0; i < kControlCount; ++i) {
        const std::string name = kControlRows[i].name;
        const int first = find_named(player, name + "_map"), second = find_named(player, name + "_map_2");
        if (first < 0 || second < 0) continue;
        const WorldTransform a = player.world(first), b = player.world(second);
        const float x = mouse.pointer().x, middle = (a.origin_x + b.origin_x) * 0.5f, half = middle - a.origin_x;
        if (std::fabs(mouse.pointer().y - a.origin_y) > 10 || x < -300 || x > b.origin_x + half) continue;
        const int column = !joypad_ && x > middle ? 1 : 0;
        if (i != row_ || column != column_) {
            row_ = i;
            column_ = column;
            show_controls(player);
        }
        return mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
    }
    return std::nullopt;
}

// ---- Rubrikenwahl ----

void OptionsScreens::setup_selector(PackagePlayer& player) const {
    if (race_) {
        for (const char* n : {"Debug", "OptionsIcon", "AcceptText"}) show_named(player, n, false);
        const int debug = find_named(player, "Debug");
        if (debug >= 0) player.set_enabled(debug, false);
        const int button = find_named(player, kRaceEntries[selected_].object);
        player.set_focus(button);
        forward_message(player, button, message::Highlight);
        return;
    }
    for (const Entry& e : kEntries) run(player, find_named(player, e.object), "Idle");
    for (const char* n : {"HelpIcon", "font_arial"}) hide_prefixed(player, n);
    const Entry& e = kEntries[selected_];
    player.set_focus(find_named(player, e.object));
    run(player, find_named(player, numbered("Highlight%02d", selected_ + 1)), "HighLight");
    const int description = find_named(player, "Description");
    if (description >= 0) player.set_label(description, e.blurb);
    run(player, description, "FadeIn");
}

void OptionsScreens::select_entry(PackagePlayer& player, int entry) {
    if (race_)
        forward_message(player, find_named(player, kRaceEntries[selected_].object), message::Unhighlight);
    else
        run(player, find_named(player, numbered("Highlight%02d", selected_ + 1)), "UnHighLight");
    selected_ = entry;
    setup_selector(player);
}

std::optional<Screen> OptionsScreens::press_selector(MenuKey key, PackagePlayer& player) {
    if (key == MenuKey::Up || key == MenuKey::Down) {
        select_entry(player, step_in(selected_, key == MenuKey::Up ? -1 : 1, race_ ? kRaceEntryCount : kEntryCount));
    } else if (key == MenuKey::Accept) {
        if (!race_ && std::string(kEntries[selected_].object) == "Credits") {
            return Screen::Credits;
        } else if (!race_ && std::string(kEntries[selected_].object) == "EATrax") {
            return Screen::OptionsTrax;
        } else if (!race_ && !available(kEntries[selected_].category)) {
            dialog_ = kFeatureDisabledText;
        } else {
            category_ = race_ ? kRaceEntries[selected_].category : OptionsCategory(kEntries[selected_].category);
            row_ = 0;
            return Screen::OptionsList;
        }
    } else if (key == MenuKey::Back) {
        return Screen::MainMenu;
    }
    return std::nullopt;
}

// ---- Einstellungsliste ----

// Hauptmenü: Screen_MU_Options_PC. Pausemenü: Screen_MU_PauseOptions_PC 0x4bd900, Zeilen je Rubrik in 0x4c1b50
// (Audio: Volume, Music, Speech auf den Reglern 4, 5, 3), 0x4c1ca0 (Camera), 0x4c1dc0 (Car), 0x4c1e80 (Controller:
// Vibration), 0x4c1ed0 (Display), 0x4c20e0 (HUD).
std::vector<OptionsScreens::Row> OptionsScreens::rows(const LanguageTable& language) const {
    const Settings& s = settings();
    const GameOptions& o = s.options;
    const std::u16string on = text(language, 0x63c), off = text(language, 0xccfa);
    auto row = [&](uint32_t label, const std::u16string& value, Kind kind, Setting setting) {
        Row r;
        r.label = text(language, label);
        r.value = value;
        r.kind = kind;
        r.setting = setting;
        return r;
    };
    auto choice = [&](uint32_t label, const std::u16string& value, Setting setting) {
        return row(label, value, Kind::Choice, setting);
    };
    auto missing = [&](uint32_t label, const std::u16string& value, Kind kind) {
        return row(label, value, kind, Setting::None);
    };
    auto toggle = [&](uint32_t label, bool value, Setting setting) { return choice(label, value ? on : off, setting); };
    auto track_map = [&] {
        return choice(0xd67d2086,
                      o.track_map == TrackMapMode::Off
                          ? off
                          : text(language, o.track_map == TrackMapMode::TwoD ? 0xeaf13f17 : 0x496817d5),
                      Setting::TrackMap);
    };
    std::vector<Row> r;
    switch (category_) {
        case OptionsCategory::Audio: {
            // Volume, Speech and Movie, Music, Sound Effects, Car, Tire (0x4cf570..0x4cf7a0).
            const uint32_t labels[kVolumeCount] = {0xd677fcf8, 0x13b655c5, 0x1283f74e,
                                                   0x3d5027d5, 0xf4795683, 0x9a03c0a1};
            auto volume = [&](VolumeKind kind, Kind look, int slider) {
                const size_t i = size_t(kind);
                Row v = row(labels[i], {}, look, Setting::Volume);
                v.volume = i;
                v.level = o.volume[i];
                v.max = kVolumeSteps;
                v.slider = slider;
                r.push_back(v);
            };
            if (race_) {
                volume(VolumeKind::Master, Kind::Knob, 4);
                volume(VolumeKind::Music, Kind::Knob, 5);
                volume(VolumeKind::Speech, Kind::Knob, 3);
            } else {
                for (size_t i = 0; i < kVolumeCount; ++i) volume(VolumeKind(i), Kind::Volume, 0);
            }
            break;
        }
        case OptionsCategory::Camera: {
            const uint32_t cameras[3] = {0xa618, 0x029248f5, 0xf7a348fa};  // Far, Close, Bumper Cam
            r.push_back(choice(0xcadb45d2, text(language, cameras[o.drive_camera % 3]), Setting::DriveCamera));
            Row jump = row(0xee3ea0d4, {}, Kind::Knob, Setting::JumpCamera);
            jump.level = o.jump_camera;
            jump.max = kJumpCameraMax;
            jump.slider = 1;
            r.push_back(jump);
            break;
        }
        case OptionsCategory::Car:
            // In a drag race the first row is "Shift Assist" (0x4be9a0).
            if (race_ && drag_)
                r.push_back(toggle(0x890fa231, o.shift_assist, Setting::ShiftAssist));
            else
                r.push_back(choice(0x30003d27, text(language, o.manual_transmission ? 0x1b3a2485 : 0x61cb0720),
                                   Setting::Transmission));
            r.push_back(toggle(0x15aa8262, o.stability_control, Setting::StabilityControl));  // 0x4d0180
            break;
        case OptionsCategory::Controller:
            // Das Original zeigt im Pausemenü nur "Vibration"; die Tastenbelegung dort ist eine Ergänzung.
            r.push_back(row(0xb1ee5266, {}, Kind::Action, Setting::ControllerSetup));  // Controller Setup
            r.push_back(missing(0xc4de788b, off, Kind::Choice));                       // Vibration
            break;
        case OptionsCategory::Display:
            if (race_) {
                r.push_back(toggle(0x5e51cab9, o.hud_gauges, Setting::Gauges));
                // "Customize" opens the settings of the graphics card (0x4bf770: PC_Customize_Graphics.fng).
                r.push_back(row(0x111ec4d4, {}, Kind::Action, Setting::ConfigureGraphics));
                if (mirror_row_) r.push_back(toggle(0xd02c18bc, o.hud_mirror, Setting::Mirror));  // 0x4bf2d0
                r.push_back(track_map());
                break;
            }
            r.push_back(track_map());
            r.push_back(
                choice(0x51735c50, text(language, o.speed_in_mph ? 0x8569ab44 : 0x8569a25f), Setting::SpeedUnits));
            r.push_back(row(0x16175623, {}, Kind::Action, Setting::SetupHud));           // Setup Player HUD
            r.push_back(row(0x3b35ff73, {}, Kind::Action, Setting::ConfigureGraphics));  // Configure Graphics Card
            r.push_back(toggle(0xa9877c52, o.hud_leader_board, Setting::LeaderBoard));
            break;
        case OptionsCategory::Hud:
            r.push_back(choice(0xe6adc177, text(language, split_time_label(o.split_time)), Setting::SplitTime));
            r.push_back(toggle(0xb97124d2, o.hud_position, Setting::Position));
            r.push_back(toggle(0xa9877c52, o.hud_leader_board, Setting::LeaderBoard));
            r.push_back(toggle(0xcd432be5, o.hud_lap_info, Setting::LapInfo));
            r.push_back(toggle(0x51493c59, o.hud_score, Setting::Score));  // 0x4c00a0
            break;
        case OptionsCategory::SaveLoad:  // 0x4d3b60
            r.push_back(row(0xa8f5ef7a, {}, Kind::Action, Setting::SaveGame));
            r.push_back(row(0xc73ca184, {}, Kind::Action, Setting::LoadGame));
            break;
        case OptionsCategory::Trailers:
            for (const size_t i : trailers_) r.push_back(row(kTrailers[i].label, {}, Kind::Action, Setting::Trailer));
            break;
        case OptionsCategory::Graphics: {
            const DisplaySettings& d = s.display;
            auto own = [&](const char* label, const std::u16string& value, Setting setting) {
                Row v;
                v.label = widen(label);
                v.value = value;
                v.setting = setting;
                return v;
            };
            const char* mode = d.mode == WindowMode::Borderless  ? "Borderless"
                               : d.mode == WindowMode::Exclusive ? "Fullscreen"
                                                                 : "Window";
            r.push_back(own("Window Mode:", widen(mode), Setting::WindowMode));
            r.push_back(own("Resolution:",
                            widen(d.width > 0 ? std::to_string(d.width) + " x " + std::to_string(d.height)
                                              : std::string("Automatic")),
                            Setting::Resolution));
            r.push_back(own("Integer Scaling:", d.integer_scale ? on : off, Setting::IntegerScale));
            r.push_back(own("Borders:", widen(d.blur_borders ? "Blur" : "Black"), Setting::Borders));
            break;
        }
    }
    return r;
}

void OptionsScreens::change(const Row& row, int step) {
    changes_.save = true;
    Settings& s = settings();
    GameOptions& o = s.options;
    DisplaySettings& d = s.display;
    switch (row.setting) {
        case Setting::Volume: {
            int& v = o.volume[row.volume];
            v = std::clamp(v + step, 0, kVolumeSteps);
            changes_.audio = true;
            break;
        }
        case Setting::DriveCamera:
            o.drive_camera = step_in(o.drive_camera, step, 3);
            break;
        case Setting::JumpCamera: {
            // Stufen 0, 64, 128, 192, 255 (Schritt 64, oben abgeschnitten).
            const int stage = std::clamp((o.jump_camera + kJumpCameraStep / 2) / kJumpCameraStep + step, 0, 4);
            o.jump_camera = (std::min)(stage * kJumpCameraStep, kJumpCameraMax);
            break;
        }
        case Setting::Transmission:
            o.manual_transmission = !o.manual_transmission;
            break;
        case Setting::StabilityControl:
            o.stability_control = !o.stability_control;
            break;
        case Setting::ShiftAssist:
            o.shift_assist = !o.shift_assist;
            break;
        case Setting::TrackMap: {
            // Rechts: 3-D, Off, 2-D (0x4d0760).
            const TrackMapMode order[3] = {TrackMapMode::ThreeD, TrackMapMode::Off, TrackMapMode::TwoD};
            const int i = int(std::find(order, order + 3, o.track_map) - order) % 3;
            o.track_map = order[step_in(i, step, 3)];
            break;
        }
        case Setting::SpeedUnits:
            o.speed_in_mph = !o.speed_in_mph;
            break;
        case Setting::Gauges:
            o.hud_gauges = !o.hud_gauges;
            break;
        case Setting::Position:
            o.hud_position = !o.hud_position;
            break;
        case Setting::LeaderBoard:
            o.hud_leader_board = !o.hud_leader_board;
            break;
        case Setting::LapInfo:
            o.hud_lap_info = !o.hud_lap_info;
            break;
        case Setting::SplitTime:
            o.split_time = step_split_time(o.split_time, step);  // 0x4bff40
            break;
        case Setting::Score:
            o.hud_score = !o.hud_score;
            break;
        case Setting::Mirror:
            o.hud_mirror = !o.hud_mirror;
            break;
        case Setting::WindowMode: {
            const WindowMode modes[3] = {WindowMode::Windowed, WindowMode::Borderless, WindowMode::Exclusive};
            const int i = int(std::find(modes, modes + 3, d.mode) - modes) % 3;
            d.mode = modes[step_in(i, step, 3)];
            if (d.mode != WindowMode::Windowed) d.fullscreen = d.mode;
            break;
        }
        case Setting::Resolution: {
            int i = 0;
            for (int k = 0; k < kSizeCount; ++k)
                if (kSizes[k][0] == d.width && kSizes[k][1] == d.height) i = k;
            i = step_in(i, step, kSizeCount);
            d.width = kSizes[i][0];
            d.height = kSizes[i][1];
            break;
        }
        case Setting::IntegerScale:
            d.integer_scale = !d.integer_scale;
            break;
        case Setting::Borders:
            d.blur_borders = !d.blur_borders;
            break;
        case Setting::None:
        case Setting::ControllerSetup:
        case Setting::ConfigureGraphics:
        case Setting::SetupHud:
        case Setting::SaveGame:
        case Setting::LoadGame:
        case Setting::Trailer:
            break;
    }
}

void OptionsScreens::setup_list(PackagePlayer& player, const LanguageTable& language) {
    // OptionsMenu::Setup 0x4d0b70 blendet erst alle zehn Zeilen aus, jede Rubrik zeigt dann ihre.
    for (int n = 1; n <= kRowSlots; ++n) {
        for (const char* p : {"OptionName_%d", "OptionNametext_%d", "OptionData_%d", "LeftArrow_%d", "RightArrow_%d",
                              "option_buttonL_%02d", "option_buttonR_%02d", "minus_%02d", "plus_%02d", "SliderBase_%d",
                              "Slider_%d", "VolSlider_Group_%d", "VolSliderBase_%d"})
            show_named(player, numbered(p, n), false);
        for (int k = 1; k <= kVolumeSteps; ++k)
            show_named(player, "VolSlider_" + std::to_string(n) + "_" + std::to_string(k), false);
    }
    // Leere Gruppen der Lautstärkeregler im Paket des Pausemenüs.
    for (const char* n : {"AmbientVolSlider_1", "MusicVolSlider"}) show_named(player, n, false);
    // Fußzeile mit Tastensymbolen der Konsole.
    for (const char* n : {"HelpIcon", "help", "OptionsIcon"}) show_named(player, n, false);
    for (size_t i = 0; i < player.object_count(); ++i)
        if (player.package().objects[i].label_hash == 1334274927u) player.set_visible(int(i), false);  // "Accept"
    if (race_) {
        for (const RaceEntry& e : kRaceEntries)
            if (e.category == category_) set_named_text(player, "OptionTitle", language_label(language, e.title));
        if (category_ == OptionsCategory::Graphics)
            set_named_text(player, "OptionTitle", text(language, kGraphicsTitle));
    } else {
        static const uint32_t titles[] = {
            0x0cc8d672, 0xa928eae9, 1826249782u, 0x66e81a04, 777800662u, kGraphicsTitle, 0 /* HUD: pause menu only */,
            0x767e408e, 0x4853c106};
        const int title = find_named(player, "MenuTitle");
        if (title >= 0) player.set_label(title, titles[int(category_)]);
    }

    const std::vector<Row> list = rows(language);
    row_ = std::clamp(row_, 0, int(list.size()) - 1);
    for (int i = 0; i < int(list.size()); ++i) {
        const int n = i + 1;
        const Row& row = list[size_t(i)];
        const int button = find_named(player, numbered("OptionName_%d", n));
        show_named(player, numbered("OptionName_%d", n), true);
        if (button >= 0) player.set_enabled(button, true);
        show_named(player, numbered("OptionNametext_%d", n), true);
        if (row.kind == Kind::Volume) {
            for (const char* p : {"VolSlider_Group_%d", "VolSliderBase_%d", "minus_%02d", "plus_%02d"})
                show_named(player, numbered(p, n), true);
        } else if (row.kind == Kind::Choice) {
            for (const char* p : {"OptionData_%d", "LeftArrow_%d", "RightArrow_%d"})
                show_named(player, numbered(p, n), true);
        } else if (row.kind == Kind::Knob) {
            // Das Paket legt jeden Regler auf seine Zeile (die Sprungkamera: Regler 1 in der zweiten).
            for (const char* p : {"SliderBase_%d", "Slider_%d"}) show_named(player, numbered(p, row.slider), true);
            if (row.setting == Setting::Volume)
                for (const char* p : {"minus_%02d", "plus_%02d"}) show_named(player, numbered(p, n), true);
        }
        if (!row.available())
            for (const char* p : {"OptionNametext_%d", "OptionData_%d"})
                player.set_inactive(find_named(player, numbered(p, n)));
    }
    show_list(player, language);
    focus_row(player, row_);
}

void OptionsScreens::show_list(PackagePlayer& player, const LanguageTable& language) {
    const std::vector<Row> list = rows(language);
    for (int i = 0; i < int(list.size()); ++i) {
        const int n = i + 1;
        const Row& row = list[size_t(i)];
        set_named_text(player, numbered("OptionNametext_%d", n), row.label);
        set_named_text(player, numbered("OptionData_%d", n), row.value);
        if (row.kind == Kind::Volume) {
            for (int k = 1; k <= kVolumeSteps; ++k)
                show_named(player, "VolSlider_" + std::to_string(n) + "_" + std::to_string(k), k <= row.level);
        } else if (row.kind == Kind::Knob) {
            // Knopfmitte = linker Rand der Bahn + Anteil * Breite (Slider::Draw 0x59ee90).
            const int base = find_named(player, numbered("SliderBase_%d", row.slider));
            const int knob = find_named(player, numbered("Slider_%d", row.slider));
            if (base < 0 || knob < 0) continue;
            const ObjectData& b = player.state(size_t(base)).data;
            const ObjectData& k = player.state(size_t(knob)).data;
            const float width = b.f(data_offset::Size);
            const float x = b.f(data_offset::Position) - width * 0.5f + width * float(row.level) / float(row.max);
            player.place(knob, x, b.f(data_offset::Position + 1), k.f(data_offset::Size), k.f(data_offset::Size + 1),
                         255);
        }
    }
}

// OptionName_N sind unsichtbare Knöpfe. Ihre Antworten (Art 1: Nachricht an ein anderes Objekt) bringen Balken und
// Text zum Leuchten; PackagePlayer wertet diese Art nicht selbst aus.
void OptionsScreens::focus_row(PackagePlayer& player, int row) {
    auto light = [&](int n, uint32_t message) {
        forward_message(player, find_named(player, numbered("OptionName_%d", n)), message);
        // Im Paket des Pausemenüs reichen die Knöpfe nichts weiter: die Beschriftung direkt ansprechen.
        const int label = race_ ? find_named(player, numbered("OptionNametext_%d", n)) : -1;
        if (label >= 0) player.send(label, message);
    };
    if (row_ != row) light(row_ + 1, message::Unhighlight);
    row_ = row;
    player.set_focus(find_named(player, numbered("OptionName_%d", row + 1)));
    light(row + 1, message::Highlight);
}

std::optional<Screen> OptionsScreens::press_list(MenuKey key, PackagePlayer& player, const LanguageTable& language) {
    const std::vector<Row> list = rows(language);
    if (list.empty()) return std::nullopt;
    const Row& row = list[size_t(row_)];
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
            focus_row(player, step_in(row_, key == MenuKey::Up ? -1 : 1, int(list.size())));
            break;
        case MenuKey::Left:
        case MenuKey::Right:
            if (row.kind == Kind::Action) break;
            if (!row.available()) {
                dialog_ = kFeatureDisabledText;
                break;
            }
            change(row, key == MenuKey::Left ? -1 : 1);
            show_list(player, language);
            break;
        case MenuKey::Accept:
            if (!row.available()) {
                dialog_ = kFeatureDisabledText;
            } else if (row.setting == Setting::ControllerSetup) {
                row_ = 0, column_ = 0, joypad_ = false;
                return Screen::OptionsControls;
            } else if (row.setting == Setting::SetupHud) {
                return Screen::OptionsHud;
            } else if (row.setting == Setting::ConfigureGraphics) {
                category_ = OptionsCategory::Graphics;
                row_ = 0;
                return Screen::OptionsList;
            } else if (row.setting == Setting::SaveGame || row.setting == Setting::LoadGame) {
                return Screen::LoadSave;  // saving: the first row, save_chosen()
            } else if (row.setting == Setting::Trailer) {
                trailer_ = kTrailers[trailers_[size_t(row_)]].file;
            }
            break;
        case MenuKey::Back:
            changes_.save = true;
            if (category_ == OptionsCategory::Graphics) {
                changes_.display = true;
                category_ = OptionsCategory::Display;
                row_ = race_ ? 1 : 3;
                return Screen::OptionsList;
            }
            return Screen::Options;
        case MenuKey::Customize:
        case MenuKey::Delete:
        case MenuKey::Quit:
            break;
    }
    return std::nullopt;
}

// ---- Tastenbelegung ----

void OptionsScreens::setup_controls(PackagePlayer& player) {
    for (const char* n : {"Hud_key_", "device", "shadow_tab_04", "shadow_tab_05", "shadow_tab_06"})
        hide_prefixed(player, n);
    for (size_t i = 0; i < player.object_count(); ++i) run(player, int(i), "APPEAR");
    for (const char* n : {"keyboard_text", "joypad_text", "wheel_text"}) run(player, find_named(player, n), "idle");
    run(player, find_named(player, joypad_ ? "joypad_text" : "keyboard_text"), "pressed");
    // Lenkräder nutzen dieselbe Belegung wie Joypads, der Reiter ist deshalb ohne Funktion.
    run(player, find_named(player, "wheel_text"), "Disabled");
    run(player, find_named(player, "Description"), "FadeIn");
}

void OptionsScreens::show_controls(PackagePlayer& player) {
    const ControlBindings& b = settings().options.bindings;
    for (int i = 0; i < kControlCount; ++i) {
        const std::string name = kControlRows[i].name;
        const ActionBinding& a = b[kControlRows[i].action];
        const bool focused = i == row_;
        const int label = find_named(player, name + "_text");
        if (label >= 0) player.send(label, focused ? message::Highlight : message::Unhighlight);
        const char* const suffix[2] = {"_map", "_map_2"};
        for (int c = 0; c < 2; ++c) {
            const int o = find_named(player, name + suffix[c]);
            if (o < 0) continue;
            const bool here = focused && (joypad_ ? c == 0 : c == column_);
            std::string value = joypad_ ? joy_name(a.joy) : key_name(a.keys[c]);
            if (value == "None") value = "-";
            if (here && capturing_) value = "...";
            player.set_visible(o, !joypad_ || c == 0);
            player.set_text(o, widen(value));
            player.send(o, here ? message::Highlight : message::Unhighlight);
        }
    }
    if (joypad_)  // eine Spalte: die Überschrift "Secondary" fällt weg
        for (size_t i = 0; i < player.object_count(); ++i)
            if (player.package().objects[i].label_hash == 3110323385u) player.set_visible(int(i), false);
    std::string hint = "Enter: change   Z: defaults   Backspace: back";
    if (capturing_) hint = joypad_ ? "Press a button or move an axis. Escape cancels." : "Press a key. Escape cancels.";
    if (row_ < 0) hint = "Left/Right: keyboard or joypad";
    set_named_text(player, "Description", hint);
}

std::optional<Screen> OptionsScreens::press_controls(MenuKey key, PackagePlayer& player) {
    if (capturing_) {
        if (key == MenuKey::Back) cancel_capture(player);
        return std::nullopt;
    }
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
            // -1 ist die Reiterzeile über der ersten Aktion.
            row_ = step_in(row_ + 1, key == MenuKey::Up ? -1 : 1, kControlCount + 1) - 1;
            break;
        case MenuKey::Left:
        case MenuKey::Right:
            if (row_ < 0) {
                joypad_ = !joypad_;
                column_ = 0;
                return Screen::OptionsControls;
            }
            column_ = joypad_ ? 0 : 1 - column_;
            break;
        case MenuKey::Accept:
            if (row_ >= 0) capturing_ = true;
            break;
        case MenuKey::Back:
            changes_.save = true;
            category_ = OptionsCategory::Controller;
            row_ = 0;
            return Screen::OptionsList;
        case MenuKey::Customize: {
            changes_.save = true;
            ControlBindings& b = settings().options.bindings;
            for (size_t i = 0; i < kGameActionCount; ++i) {
                if (joypad_)
                    b.action[i].joy = default_bindings().action[i].joy;
                else
                    b.action[i].keys = default_bindings().action[i].keys;
            }
            break;
        }
        case MenuKey::Delete:
        case MenuKey::Quit:
            break;
    }
    show_controls(player);
    return std::nullopt;
}

void OptionsScreens::capture_key(int virtual_key, PackagePlayer& player) {
    if (!capturing_) return;
    if (virtual_key == 0x1b) {  // Escape
        cancel_capture(player);
        return;
    }
    if (joypad_ || row_ < 0 || !is_bindable_key(virtual_key)) return;
    settings().options.bindings.bind_key(kControlRows[row_].action, column_, virtual_key);
    changes_.save = true;
    capturing_ = false;
    show_controls(player);
}

void OptionsScreens::capture_joy(const JoyInput& input, PackagePlayer& player) {
    if (!capturing_ || !joypad_ || row_ < 0 || !input) return;
    settings().options.bindings.bind_joy(kControlRows[row_].action, input);
    changes_.save = true;
    capturing_ = false;
    show_controls(player);
}

void OptionsScreens::cancel_capture(PackagePlayer& player) {
    capturing_ = false;
    show_controls(player);
}

}  // namespace nfsu::frontend
