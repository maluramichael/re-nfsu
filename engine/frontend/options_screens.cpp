#include "frontend/options_screens.h"

#include <algorithm>
#include <array>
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

std::u16string text(const LanguageTable& language, uint32_t hash) {
    const std::u16string* s = language.find(hash);
    return s ? *s : std::u16string();
}

// "Player %d Controller Setup" of the console versions. The French text has no number and would read like the row of
// player 1, so "Player 2" follows it there.
std::u16string second_controller_label(const LanguageTable& language) {
    std::u16string label = text(language, 0xdf35aab4);
    const size_t number = label.find(u"%d");
    if (number == std::u16string::npos) return label + u" " + text(language, 0xd87133bd);
    return label.replace(number, 2, u"2");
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

// Rows of HUD in the pause menu, "Split Time" stands above them in every race. The order of the questions is that of
// 0x4c2000: a time trial on an open road has the rows of a sprint.
struct HudRows {
    bool position, leader_board, lap_info, score;
};
HudRows hud_rows(const PausedRace& race) {
    const bool sprint = race.mode == StyleMode::Sprint;
    if (race.mode == StyleMode::Drag) return {true, false, false, race.one_player};  // 0x4c2190
    if (race.mode == StyleMode::Drift) return {true, true, true, true};              // 0x4c20e0
    if (race.free_run) return {false, false, !sprint, false};                        // 0x4c2230
    if (sprint) return {true, true, false, race.one_player};                         // 0x4c2390
    if (race.time_limit) return {true, false, false, true};                          // 0x4c2440
    return {true, true, true, race.one_player};                                      // 0x4c22c0
}

}  // namespace

void OptionsScreens::reset() {
    selected_ = 0;
    row_ = 0;
    graphics_row_ = 0;
    customize_row_ = 0;
    capturing_ = false;
    pending_renderer_.reset();
    pending_default_ = false;
    question_sent_ = false;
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
    if (screen == Screen::OptionsGraphics) return "PC_graphics.fng";
    if (screen == Screen::OptionsGraphicsCustomize) return "PC_customize_graphics.fng";
    return joypad_ ? "PC_joypad_config.fng" : "PC_keyboard_config.fng";
}

void OptionsScreens::setup(Screen screen, PackagePlayer& player, const LanguageTable& language) {
    if (screen == Screen::Options)
        setup_selector(player);
    else if (screen == Screen::OptionsList)
        setup_list(player, language);
    else if (screen == Screen::OptionsTrax) {
        if (!own_files_.empty()) own_list_ = own_song_list(own_files_, settings().options.own_songs);
        trax_.open(player, language, trax_list());
        changes_.preview = trax_list().entries[0].song;
    } else if (screen == Screen::OptionsHud) {
        hud_setup_.open(player, language, settings().options);
    } else if (screen == Screen::OptionsGraphics)
        setup_graphics(player);
    else if (screen == Screen::OptionsGraphicsCustomize)
        setup_customize(player);
    else
        setup_controls(player), show_controls(player);
}

std::optional<Screen> OptionsScreens::press(Screen screen, MenuKey key, PackagePlayer& player,
                                            const LanguageTable& language) {
    if (screen == Screen::Options) return press_selector(key, player);
    if (screen == Screen::OptionsList) return press_list(key, player, language);
    if (screen == Screen::OptionsTrax) return press_trax(key, player, language);
    if (screen == Screen::OptionsHud) return press_hud_setup(key, player, language);
    if (screen == Screen::OptionsGraphics) return press_graphics(key, player);
    if (screen == Screen::OptionsGraphicsCustomize) return press_customize(key, player);
    return press_controls(key, player);
}

void OptionsScreens::set_songs(std::vector<SongText> songs) {
    own_files_.clear();
    for (const SongText& song : songs)
        if (!song.file.empty()) own_files_.push_back(song.file);
    trax_.set_songs(std::move(songs));
}

SongList& OptionsScreens::trax_list() {
    return own_files_.empty() ? settings().options.songs : own_list_;
}

// The file of the selected row keeps its switch by name. All is what a new file has, it needs no entry.
void OptionsScreens::keep_own_song() {
    const SongEntry& entry = own_list_.entries[size_t(trax_.selected())];
    const std::string& file = own_files_[size_t(entry.song)];
    if (entry.mode == SongMode::All)
        settings().options.own_songs.erase(file);
    else
        settings().options.own_songs[file] = entry.mode;
}

std::optional<Screen> OptionsScreens::press_trax(MenuKey key, PackagePlayer& player, const LanguageTable& language) {
    SongList& songs = trax_list();
    if (key == MenuKey::Back) {
        changes_.save = changes_.songs = changes_.preview_end = true;
        changes_.preview.reset();
        return Screen::Options;
    }
    if (trax_.press(key, player, language, songs)) {
        changes_.save = changes_.songs = true;
        if (songs.own) keep_own_song();
    }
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
        if (picked) changes_.preview = trax_list().entries[size_t(trax_.selected())].song;
        return key;
    }
    if (screen == Screen::OptionsHud) return hud_setup_.point(mouse, player);
    if (screen == Screen::OptionsGraphics) return point_graphics(mouse, player);
    if (screen == Screen::OptionsGraphicsCustomize) return point_customize(mouse, player);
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
        if (row.kind == Kind::Action) return MenuKey::Accept;
        if (!row.available()) return row.setting == Setting::None ? std::nullopt : std::optional(MenuKey::Accept);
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

// ---- Rubrikenwahl ----

void OptionsScreens::setup_selector(PackagePlayer& player) const {
    if (race_) {
        for (const char* n : {"Debug", "OptionsIcon", "AcceptText"}) show_named(player, n, false);
        const int debug = find_named(player, "Debug");
        if (debug >= 0) player.set_enabled(debug, false);
        player.set_focus(find_named(player, kRaceEntries[selected_].object));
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
    if (!race_) run(player, find_named(player, numbered("Highlight%02d", selected_ + 1)), "UnHighLight");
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
// Vibration), 0x4c1ed0 (Display), 0x4c2000 (HUD).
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
    auto toggle = [&](uint32_t label, bool value, Setting setting) { return choice(label, value ? on : off, setting); };
    auto track_map = [&] {
        return choice(0xd67d2086,
                      o.track_map == TrackMapMode::Off
                          ? off
                          : text(language, o.track_map == TrackMapMode::TwoD ? 0xeaf13f17 : 0x496817d5),
                      Setting::TrackMap);
    };
    auto window_settings_row = [&] {
        Row r;
        r.label = widen("Window Settings:");
        r.kind = Kind::Action;
        r.setting = Setting::ConfigureWindow;
        return r;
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
            constexpr uint32_t kDragCameras = 0x9200eaed;                  // fourth choice in a drag race (0x4be510)
            const uint32_t chosen = in_drag() && o.drag_cameras ? kDragCameras : cameras[o.drive_camera % 3];
            r.push_back(choice(0xcadb45d2, text(language, chosen), Setting::DriveCamera));
            Row jump = row(0xee3ea0d4, {}, Kind::Knob, Setting::JumpCamera);
            jump.level = o.jump_camera;
            jump.max = kJumpCameraMax;
            jump.slider = 1;
            r.push_back(jump);
            break;
        }
        case OptionsCategory::Car:
            // In a drag race the first row is "Shift Assist" (0x4be9a0).
            if (in_drag())
                r.push_back(toggle(0x890fa231, o.shift_assist, Setting::ShiftAssist));
            else
                r.push_back(choice(0x30003d27, text(language, o.manual_transmission ? 0x1b3a2485 : 0x61cb0720),
                                   Setting::Transmission));
            r.push_back(toggle(0x15aa8262, o.stability_control, Setting::StabilityControl));  // 0x4d0180
            if (in_drag()) r.push_back(toggle(0x574dd47c, o.drag_damage, Setting::Damage));   // 0x4bedb0
            break;
        case OptionsCategory::Controller:
            // Das Original zeigt im Pausemenü nur "Vibration"; die Tastenbelegung dort ist eine Ergänzung.
            r.push_back(row(0xb1ee5266, {}, Kind::Action, Setting::ControllerSetup));  // Controller Setup
            r.push_back(toggle(0xc4de788b, o.vibration, Setting::Vibration));          // Vibration
            r.push_back(row(0, {}, Kind::Action, Setting::SecondControllerSetup));     // own addition, split screen
            r.back().label = second_controller_label(language);
            break;
        case OptionsCategory::Display:
            if (race_) {
                r.push_back(toggle(0x5e51cab9, o.hud_gauges, Setting::Gauges));
                // "Customize" opens PC_Customize_Graphics.fng (0x4bf770).
                r.push_back(row(0x111ec4d4, {}, Kind::Action, Setting::ConfigureGraphics));
                r.push_back(window_settings_row());
                if (mirror_row_) r.push_back(toggle(0xd02c18bc, o.hud_mirror, Setting::Mirror));  // 0x4bf2d0
                r.push_back(track_map());
                break;
            }
            r.push_back(track_map());
            r.push_back(
                choice(0x51735c50, text(language, o.speed_in_mph ? 0x8569ab44 : 0x8569a25f), Setting::SpeedUnits));
            r.push_back(row(0x16175623, {}, Kind::Action, Setting::SetupHud));           // Setup Player HUD
            r.push_back(row(0x3b35ff73, {}, Kind::Action, Setting::ConfigureGraphics));  // Configure Graphics Card
            r.push_back(window_settings_row());
            r.push_back(toggle(0xa9877c52, o.hud_leader_board, Setting::LeaderBoard));
            break;
        case OptionsCategory::Hud: {
            const HudRows shown = hud_rows(race_.value_or(PausedRace{}));
            r.push_back(choice(0xe6adc177, text(language, split_time_label(o.split_time)), Setting::SplitTime));
            if (shown.position) r.push_back(toggle(0xb97124d2, o.hud_position, Setting::Position));
            if (shown.leader_board) r.push_back(toggle(0xa9877c52, o.hud_leader_board, Setting::LeaderBoard));
            if (shown.lap_info) r.push_back(toggle(0xcd432be5, o.hud_lap_info, Setting::LapInfo));
            if (shown.score) r.push_back(toggle(0x51493c59, o.hud_score, Setting::Score));  // 0x4c00a0
            break;
        }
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
            r.push_back(own("Integer Scaling:", d.integer_scale ? on : off, Setting::IntegerScale));
            r.push_back(own("Borders:", widen(d.blur_borders ? "Blur" : "Black"), Setting::Borders));
            r.push_back(own("VSync:", d.vsync ? on : off, Setting::VSync));
            const render::BuiltBackends backends = render::built_backends();
            if (backends.count <= 1) {
                const render::Backend only = backends.count == 1 ? backends.data[0] : render::default_backend();
                Row renderer = own("Renderer*:", widen(render::backend_label(only)), Setting::None);
                r.push_back(renderer);  // disabled row with its value still visible
            } else {
                r.push_back(own("Renderer*:", widen(render::backend_label(render::effective_backend(d.renderer))),
                                Setting::Renderer));
            }
            break;
        }
    }
    return r;
}

void OptionsScreens::change(const Row& row, int step) {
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
        case Setting::DriveCamera: {
            const bool drag = in_drag();
            const int now = drag && o.drag_cameras ? kDriveCameras : o.drive_camera;
            const int next = step_in(now, step, drag ? kDriveCameras + 1 : kDriveCameras);
            if (drag) o.drag_cameras = next == kDriveCameras;
            if (next < kDriveCameras) o.drive_camera = next;
            break;
        }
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
        case Setting::Damage:
            o.drag_damage = !o.drag_damage;
            break;
        case Setting::Vibration:
            o.vibration = !o.vibration;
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
        case Setting::IntegerScale:
            d.integer_scale = !d.integer_scale;
            changes_.live_display = true;
            break;
        case Setting::Borders:
            d.blur_borders = !d.blur_borders;
            changes_.live_display = true;
            break;
        case Setting::VSync:
            d.vsync = !d.vsync;
            changes_.live_display = true;
            break;
        case Setting::Renderer: {
            const render::BuiltBackends backends = render::built_backends();
            if (backends.count <= 1) break;
            const render::Backend active = render::effective_backend(d.renderer);
            int i = 0;
            for (; i < int(backends.count); ++i)
                if (backends.data[size_t(i)] == active) break;
            if (i >= int(backends.count)) i = 0;
            i = step_in(i, step, int(backends.count));
            pending_renderer_ = backends.data[size_t(i)];
            pending_default_ = false;
            question_sent_ = false;
            break;
        }
        case Setting::None:
        case Setting::ControllerSetup:
        case Setting::SecondControllerSetup:
        case Setting::ConfigureGraphics:
        case Setting::ConfigureWindow:
        case Setting::SetupHud:
        case Setting::SaveGame:
        case Setting::LoadGame:
        case Setting::Trailer:
            break;
    }
    if (row.setting != Setting::Renderer) changes_.save = true;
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

// OptionName_N are invisible buttons that forward the message to the bar and the text of their row.
void OptionsScreens::focus_row(PackagePlayer& player, int row) {
    auto light = [&](int n, uint32_t message) {
        // The buttons of the pause menu forward nothing: send it to the caption.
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
                if (row.setting != Setting::None) dialog_ = kFeatureDisabledText;
                break;
            }
            change(row, key == MenuKey::Left ? -1 : 1);
            show_list(player, language);
            break;
        case MenuKey::Accept:
            if (!row.available()) {
                if (row.setting != Setting::None) dialog_ = kFeatureDisabledText;
            } else if (row.setting == Setting::ControllerSetup || row.setting == Setting::SecondControllerSetup) {
                second_player_ = row.setting == Setting::SecondControllerSetup;
                row_ = 0, column_ = 0, joypad_ = false;
                return Screen::OptionsControls;
            } else if (row.setting == Setting::SetupHud) {
                return Screen::OptionsHud;
            } else if (row.setting == Setting::ConfigureGraphics) {
                if (race_) {
                    customize_back_ = Screen::OptionsList;
                    customize_back_row_ = row_;
                    customize_back_category_ = category_;
                    customize_row_ = 0;
                    return Screen::OptionsGraphicsCustomize;
                }
                graphics_back_ = Screen::OptionsList;
                graphics_back_row_ = row_;
                graphics_back_category_ = category_;
                graphics_row_ = 0;
                return Screen::OptionsGraphics;
            } else if (row.setting == Setting::ConfigureWindow) {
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
                row_ = race_ ? 2 : 4;
                return Screen::OptionsList;
            }
            return Screen::Options;
        case MenuKey::Customize:
        case MenuKey::Delete:
        case MenuKey::Quit:
        case MenuKey::Tutorial:
            break;
    }
    return std::nullopt;
}

}  // namespace nfsu::frontend
