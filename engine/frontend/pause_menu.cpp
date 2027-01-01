#include "frontend/pause_menu.h"

#include <stdexcept>
#include <utility>

#include "assets/chunk.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/log.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "game/race_simulation.h"

namespace nfsu::frontend {
namespace {

// Liste des Schnellrennens (0x4ce370): OptionName_1..4 = Resume Race (0xf6601088), Restart (0x80833fc2, 0x4cdb60),
// Options (0xb34993c9, 0x4cda80), Leave Race (0x2086fd56). Aktionen: 0x4cdc40, 0x4cdcf0, 0x4cdca0, 0x4cddb0.
constexpr uint32_t kListLabels[4] = {0xf6601088, 0x80833fc2, 0xb34993c9, 0x2086fd56};
constexpr const char* kList = "MU_Pause_PC.fng";
constexpr const char* kDialog = "GenericOKDialog.fng";
constexpr const char* kQuestion = "GenericDialog.fng";
constexpr const char* kConfirm = "MU_PauseConfirm.fng";
constexpr const char* kMenubar = "PC_menubar.fng";

// Texts of the questions. Restart: 0x4cdcf0, the same in every race of one player. Leave Race: 0x4cddb0.
constexpr uint32_t kAskRestart = 0xe1a57d51;  // "Restart Race? Restarting causes you to lose any style points ..."
uint32_t leave_text(LeaveCost cost) {
    switch (cost) {
        case LeaveCost::Nothing:
            return 0x7e9ccc8f;  // "Quit Race?"
        case LeaveCost::Tournament:
            return 0x0a1048ab;  // "Quit Tournament? Quitting a tournament causes you to lose your tournament progress.
                                // ..."
        case LeaveCost::Series:
            return 0x5fca71b2;  // "Quit Tournament"
        case LeaveCost::Loss:
            break;
    }
    return 0x7d11e4d1;  // "Quitting out of a race counts as a loss in your stats. ..."
}

struct PackageSource {
    const char* file;
    const char* names[5];
};
constexpr PackageSource kSources[] = {
    {"Global\\INGAMEB.BUN",
     {"MU_Pause_PC.fng", "MU_PauseOptionsSelector.fng", "MU_PauseOptions_PC.fng", kMenubar, kConfirm}},
    {"FrontEnd\\FrontB.lzc", {"PC_keyboard_config.fng", "PC_joypad_config.fng"}},
    {"Global\\GLOBALB.BUN", {kDialog, kQuestion, "PC_customize_graphics.fng", nullptr}},
};

}  // namespace

RaceOptionEffects changed_options(const GameOptions& a, const GameOptions& b) {
    RaceOptionEffects e;
    e.volumes = a.volume != b.volume;
    e.camera = a.drive_camera != b.drive_camera || a.drag_cameras != b.drag_cameras;
    e.jump_camera = a.jump_camera != b.jump_camera;
    e.transmission = a.manual_transmission != b.manual_transmission || a.shift_assist != b.shift_assist;
    e.stability_control = a.stability_control != b.stability_control;
    e.damage = a.drag_damage != b.drag_damage;
    e.hud = a.track_map != b.track_map || a.hud_gauges != b.hud_gauges || a.hud_position != b.hud_position ||
            a.hud_leader_board != b.hud_leader_board || a.hud_lap_info != b.hud_lap_info ||
            a.hud_mirror != b.hud_mirror || a.hud_score != b.hud_score || a.split_time != b.split_time ||
            a.drag_track_line != b.drag_track_line;
    e.bindings = !(a.bindings == b.bindings && a.second_bindings == b.second_bindings);
    return e;
}

PausedRace paused_race(const RaceSimulation& sim) {
    PausedRace race;
    race.mode = sim.style_mode();
    race.free_run = sim.race().config().free_run;
    race.time_limit = sim.time_limit() > 0 || sim.between_games();
    race.one_player = sim.humans() == 1;
    return race;
}

LeaveCost leave_cost(const CareerRun& career) {
    return career.is_tournament() && !career.player_won() ? LeaveCost::Tournament : LeaveCost::Loss;
}

std::vector<FengPackage> PauseMenu::load_packages(const std::string& data_dir) {
    std::vector<FengPackage> out;
    for (const PackageSource& source : kSources) {
        std::vector<FengPackage> all = load_feng_packages(ChunkFile::load(path_join(data_dir, source.file)));
        for (const char* name : source.names) {
            if (!name) continue;
            const FengPackage* p = find_package(all, name);
            if (!p) throw std::runtime_error(std::string(source.file) + ": " + name + " fehlt");
            out.push_back(*p);
        }
    }
    return out;
}

PauseMenu::PauseMenu(std::vector<FengPackage> packages, const LanguageTable& language, Settings& settings,
                     const PausedRace& race)
    : packages_(std::move(packages)), language_(language), settings_(settings) {
    options_.set_settings(&settings_);
    options_.set_race(race);
    open();
}

const FengPackage& PauseMenu::require(const char* name) const {
    const FengPackage* p = find_package(packages_, name);
    if (!p) throw std::runtime_error(std::string("FEng-Paket fehlt: ") + name);
    return *p;
}

void PauseMenu::open() {
    applied_ = settings_.options;
    action_ = PauseAction::None;
    sounds_.clear();
    options_.take_changes();
    show_list("OptionName_1");
}

void PauseMenu::show_list(const char* focus) {
    screen_.reset();
    dialog_.reset();
    asked_ = PauseAction::None;
    options_question_ = false;
    player_ = std::make_unique<PackagePlayer>(require(kList));
    for (int i = 0; i < 4; ++i) {
        const int o = find_named(*player_, "OptionName_" + std::to_string(i + 1));
        if (o >= 0) player_->set_label(o, kListLabels[i]);
    }
    player_->set_focus(find_named(*player_, focus));
    bar_ = MenuBar::for_screen(&require(kMenubar), *player_);
}

void PauseMenu::show(Screen screen) {
    const char* name = options_.package(screen);
    screen_ = screen;
    dialog_.reset();
    asked_ = PauseAction::None;
    options_question_ = false;
    player_ = std::make_unique<PackagePlayer>(require(name));
    options_.setup(screen, *player_, language_);
    bar_ = MenuBar::for_screen(&require(kMenubar), *player_);
    log_line("Pause: %s", name);
}

void PauseMenu::open_dialog(uint32_t message) {
    asked_ = PauseAction::None;
    options_question_ = false;
    dialog_ = std::make_unique<PackagePlayer>(require(kDialog));
    sounds_.push_back(UiSound::Dialog);
    const int text = find_named(*dialog_, "message_blurb");
    if (text >= 0) dialog_->set_label(text, message);
    const int button = find_named(*dialog_, "button1");
    if (button >= 0) dialog_->set_label(button, string_hash("OK"));
    dialog_->set_focus(button);
}

// Quit is QUIT of the bar. Restart and Leave Race ask in a window of their own; OK sends the action to the list
// (0x4cd7b0), Cancel and Escape only close the window.
void PauseMenu::ask_before(PauseAction action) {
    if (action == PauseAction::Quit)
        dialog_ = quit_question(require(kQuestion));
    else
        dialog_ = ask(require(kConfirm), action == PauseAction::Restart ? kAskRestart : leave_text(leave_cost_));
    asked_ = action;
    options_question_ = false;
    sounds_.push_back(UiSound::Dialog);
}

// Confirmation before a setting that needs a restart (renderer), same dialog as QUIT TO WINDOWS.
void PauseMenu::ask_options(const std::u16string& text) {
    dialog_ = std::make_unique<PackagePlayer>(require(kQuestion));
    const int message = find_named(*dialog_, "message_blurb");
    if (message >= 0) dialog_->set_text(message, text);
    dialog_->set_label(find_named(*dialog_, "button1"), string_hash("OK"));
    dialog_->set_label(find_named(*dialog_, "button2"), string_hash("Cancel"));
    dialog_->set_focus(find_named(*dialog_, "button2"));
    asked_ = PauseAction::None;
    options_question_ = true;
    sounds_.push_back(UiSound::Dialog);
}

bool PauseMenu::request_quit() {
    if (dialog_) return false;
    if (capturing()) capture_key(0x1b);
    ask_before(PauseAction::Quit);
    return true;
}

void PauseMenu::press_dialog(MenuKey key) {
    if ((asked_ != PauseAction::None || options_question_) && choose_answer(*dialog_, key)) {
        sounds_.push_back(static_cast<UiSound>(key));
        return;
    }
    if (key != MenuKey::Accept && key != MenuKey::Back) return;
    const bool yes = key == MenuKey::Accept && answer_is_ok(*dialog_);
    const bool options_question = options_question_;
    if (asked_ != PauseAction::None && yes) action_ = asked_;
    if (options_question_) options_.answer_question(yes);
    asked_ = PauseAction::None;
    options_question_ = false;
    dialog_.reset();
    if (options_question && screen_) {
        show(*screen_);
        sounds_.push_back(key == MenuKey::Accept ? UiSound::Select : UiSound::Back);
        return;
    }
    sounds_.push_back(key == MenuKey::Accept ? UiSound::Select : UiSound::Back);
}

void PauseMenu::press_bar(BarAction action) {
    if (action == BarAction::Back) press(MenuKey::Back);
    if (action == BarAction::Quit && !dialog_ && !capturing()) ask_before(PauseAction::Quit);
    if (action == BarAction::Extra && !dialog_) press(MenuKey::Customize);
}

void PauseMenu::point(const MenuPointer& pointer, const std::vector<Font>* fonts) {
    if (!pointer.moved && !pointer.clicked) return;
    const MenuMouse mouse(pointer, fonts, &language_);
    if (bar_) {
        if (const std::optional<BarAction> action = bar_->point(mouse)) {
            if (pointer.clicked) press_bar(*action);
            return;
        }
    }
    if (!dialog_ && screen_) {
        if (const std::optional<MenuKey> key = options_.point(*screen_, mouse, *player_, language_)) press(*key);
        return;
    }
    PackagePlayer& front = dialog_ ? *dialog_ : *player_;
    const int button = mouse.button(front);
    if (button < 0) return;
    front.set_focus(button);
    if (pointer.clicked) press(MenuKey::Accept);
}

void PauseMenu::press(MenuKey key) {
    if (dialog_) {
        press_dialog(key);
        return;
    }
    if (key == MenuKey::Quit) {
        if (bar_ && !capturing()) ask_before(PauseAction::Quit);
        return;
    }
    const bool arrow = key == MenuKey::Up || key == MenuKey::Down || key == MenuKey::Left || key == MenuKey::Right;
    if (screen_) {
        if (arrow)
            sounds_.push_back(static_cast<UiSound>(key));
        else if (key == MenuKey::Accept)
            sounds_.push_back(UiSound::Select);
        else if (key == MenuKey::Back)
            sounds_.push_back(UiSound::Back);
        const std::optional<Screen> next = options_.press(*screen_, key, *player_, language_);
        if (next == Screen::MainMenu)  // aus der Rubrikenwahl zurück
            show_list("OptionName_3");
        else if (next)
            show(*next);
        else if (const std::optional<uint32_t> message = options_.take_dialog())
            open_dialog(*message);
        else if (const std::optional<std::u16string> question = options_.take_question())
            ask_options(*question);
        return;
    }
    // Die Liste. Die Rücktaste tut hier nichts: im laufenden Rennen verlässt sie es.
    if (key == MenuKey::Up || key == MenuKey::Down) {
        if (player_->move_focus(0, key == MenuKey::Up ? -1 : 1)) sounds_.push_back(static_cast<UiSound>(key));
        return;
    }
    if (key != MenuKey::Accept || player_->focus() < 0) return;
    const std::string choice = player_->package().objects[size_t(player_->focus())].name;
    sounds_.push_back(UiSound::Select);
    if (choice == "OptionName_1") {
        action_ = PauseAction::Resume;
    } else if (choice == "OptionName_2") {
        ask_before(PauseAction::Restart);
    } else if (choice == "OptionName_3") {
        options_.reset();
        show(Screen::Options);
    } else if (choice == "OptionName_4") {
        ask_before(PauseAction::Leave);
    }
}

void PauseMenu::escape() {
    if (dialog_ || screen_) {
        press(MenuKey::Back);
        return;
    }
    action_ = PauseAction::Resume;
    sounds_.push_back(UiSound::Back);
}

void PauseMenu::update(float dt_ms) {
    if (bar_) bar_->update(dt_ms);
    if (dialog_) {
        dialog_->update(dt_ms);
        dialog_->take_notifications();
    }
    player_->update(dt_ms);
    player_->take_notifications();  // die Tasten wertet press aus
}

PauseAction PauseMenu::take_action() {
    const PauseAction a = action_;
    action_ = PauseAction::None;
    return a;
}

RaceOptionEffects PauseMenu::take_effects() {
    const RaceOptionEffects e = changed_options(applied_, settings_.options);
    applied_ = settings_.options;
    return e;
}

std::vector<UiSound> PauseMenu::take_sounds() {
    std::vector<UiSound> out;
    out.swap(sounds_);
    return out;
}

}  // namespace nfsu::frontend
