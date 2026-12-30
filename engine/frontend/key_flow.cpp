// The keys of the menu: their sounds, the screens that take them, the arrows, Accept and Back.
#include "frontend/front_end_flow.h"

#include <optional>
#include <vector>

#include "frontend/feng_hash.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kLogOutQuestion = 0xea9cda09;  // "Warning! This will log you out of the game! ..."

bool is_arrow(MenuKey key) {
    return key == MenuKey::Up || key == MenuKey::Down || key == MenuKey::Left || key == MenuKey::Right;
}

// Step of an arrow key across (Left -1, Right 1) and down (Up -1, Down 1).
int arrow_dx(MenuKey key) {
    return key == MenuKey::Left ? -1 : key == MenuKey::Right ? 1 : 0;
}
int arrow_dy(MenuKey key) {
    return key == MenuKey::Up ? -1 : key == MenuKey::Down ? 1 : 0;
}

// Screens where Left and Right step through the list of cars.
bool steps_through_cars(Screen s) {
    return s == Screen::UgChooseCar || s == Screen::CarSelect || s == Screen::RideSelect;
}

// Screens whose code takes Accept itself, whatever has the focus.
bool accepts_without_button(Screen s) {
    return s == Screen::CarSelect || is_tuning(s) || s == Screen::UgMap || is_performance_shop(s) ||
           s == Screen::RideSelect || s == Screen::Garage || s == Screen::UgChooseCar || s == Screen::UgMagazine;
}

// Back on the screens that always lead to the same one.
struct BackStep {
    Screen from;
    Screen to;
};
constexpr BackStep kBackSteps[] = {
    {Screen::ModeSelect, Screen::MainMenu},    {Screen::Credits, Screen::Options},
    {Screen::UgRank, Screen::UgMenu},          {Screen::UgMagazineList, Screen::UgMenu},
    {Screen::UgCover, Screen::UgMagazineList}, {Screen::UgExplained, Screen::MainMenu},
    {Screen::TuningBrand, Screen::Tuning},     {Screen::RideSelect, Screen::MainMenu},
};

std::optional<Screen> back_to(Screen from) {
    for (const BackStep& step : kBackSteps)
        if (step.from == from) return step.to;
    return std::nullopt;
}

// Back from the race options: to the tracks, in the mode with several tracks to the cars (the modes without a list of
// cars to the mode selection).
Screen back_from_race_options(RaceMode mode, bool no_cars) {
    if (mode != RaceMode::SeveralTracks) return Screen::TrackSelect;
    return no_cars ? Screen::ModeSelect : Screen::CarSelect;
}

// The car selection goes on with the car of the garage, also one changed by Restore Custom Car (Speed.exe 1.4,
// 0x4abe90): the last customizable car of that name, else the one chosen before.
size_t car_after_garage(const std::vector<MenuCar>& cars, const std::string& car, size_t chosen) {
    for (size_t i = 0; i < cars.size(); ++i)
        if (cars[i].kind == MenuCarKind::Customizable && cars[i].name == car) chosen = i;
    return chosen;
}

}  // namespace

// The sound belongs to the key (FEScreenSound 0x4cd180); where the key does nothing it stays silent.
void FrontEndFlow::cue_press(MenuKey key) {
    static_assert(int(MenuKey::Up) == int(UiSound::Up) && int(MenuKey::Down) == int(UiSound::Down) &&
                      int(MenuKey::Left) == int(UiSound::Left) && int(MenuKey::Right) == int(UiSound::Right),
                  "MenuKey and UiSound count the arrows alike");
    const bool arrow = is_arrow(key);
    // The profile page has no Back and no arrow sounds while typing.
    const bool on_profile = screen_ == Screen::Profile && !dialog_;
    const bool silent = on_profile && (key == MenuKey::Back || (arrow && profiles_.typing()));
    const bool typed = screen_ == Screen::LoadSave && typing() && (key == MenuKey::Back || arrow);
    // The list of magazines picks its sounds itself (press_magazines).
    if (silent || typed || (screen_ == Screen::UgMagazineList && !dialog_ && key != MenuKey::Back)) return;
    if (arrow && (!dialog_ || question_ != Question::None))
        cue_key(static_cast<UiSound>(key));
    else if (key == MenuKey::Accept)
        cue_key(UiSound::Select);
    else if (key == MenuKey::Customize && screen_ == Screen::CarSelect && !dialog_ &&
             car_kind() == MenuCarKind::Customizable)
        sounds_.push_back(UiSound::Choose);  // 0x4bce89
    else if (key == MenuKey::Back)
        cue_key(UiSound::Back);
}

void FrontEndFlow::press(MenuKey key) {
    ++presses_;
    // The title page only knows Back (0x513c90).
    if (screen_ == Screen::UgCover && !dialog_ && key != MenuKey::Back) return;
    if (screen_ == Screen::UgReward && !dialog_) return press_reward(key);
    if (screen_ == Screen::Splash) return press_splash(key);
    cue_press(key);
    if (dialog_) {
        press_dialog(key);
        return;
    }
    if (key == MenuKey::Quit) {  // the key Q the bar shows
        if (bar_ && bar_->has(BarAction::Quit) && !typing() && !capturing()) ask_quit();
        return;
    }
    if (press_own_keys(key)) return;
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
        case MenuKey::Left:
        case MenuKey::Right:
            press_arrow(key);
            break;
        case MenuKey::Accept:
            press_accept();
            break;
        case MenuKey::Back:
            press_back();
            break;
        case MenuKey::Customize:
            // In the car list key C opens the CUSTOMIZE RIDE hub, not the tuning page directly (0x4bd0c0).
            if (screen_ == Screen::CarSelect && car_kind() == MenuCarKind::Customizable) {
                // Without career/garage data (tests) the old direct tuning page remains the fallback.
                if (career_.career()) {
                    garage_from_car_select_ = true;
                    open_garage(car(), false);
                } else {
                    show(Screen::Tuning);
                }
            } else if (screen_ == Screen::Garage) {
                if (const std::optional<UiSound> sound = garage_.extra_sound()) sounds_.push_back(*sound);
                garage_result(garage_.extra());
            } else if (screen_ == Screen::ModeSelect) {
                // The Race Options prompt of the mode list (key C / JOY_EVENT_FENG_BUTTON1) opens the options page
                // directly; its result is the message 0x9089192b in Screen_MU_QuickRaceModeSelect.
                for (const auto& [o, m] : mode_buttons_)
                    if (o == player_->focus()) mode_ = m;
                direct_options_ = true;
                show(Screen::RaceOptions);
            }
            break;
        case MenuKey::Tutorial:
            play_tutorial();
            break;
        case MenuKey::Delete:
        case MenuKey::Quit:
            break;  // Delete: only on the profile page, Quit: above
    }
}

// Screens that take every key themselves; false for the others.
bool FrontEndFlow::press_own_keys(MenuKey key) {
    if (screen_ == Screen::UgMagazineList && key != MenuKey::Back)
        press_magazines(key);
    else if (screen_ == Screen::Profile)
        press_profile(key);
    else if (screen_ == Screen::LoadSave)
        press_load_save(key);
    else if (is_online_screen(screen_))
        press_online(key);
    else if (is_options_screen(screen_))
        press_options(key);
    else
        return false;
    return true;
}

void FrontEndFlow::press_arrow(MenuKey key) {
    const int dx = arrow_dx(key);
    const int dy = arrow_dy(key);
    if (screen_ == Screen::Garage) {
        garage_.move(dx, dy);
        garage_result(GarageScreens::Result::Stay);
    } else if (steps_through_cars(screen_)) {
        step_car(dx);
    } else if (is_tuning(screen_)) {
        move_tuning(dx, dy);
    } else if (screen_ == Screen::UgRank) {
        if (dx != 0) rank_.move(dx, *player_);
    } else if (screen_ == Screen::UgStats) {
        if (dx != 0) stats_.move(dx, *player_);
    } else if (screen_ == Screen::UgMap || is_performance_shop(screen_)) {
        career_.move(screen_, dx, dy, *player_, background_.get(), language_);
        if (screen_ == Screen::UgBrand && middle_) career_.brands().show_arrows(*middle_);
        show_map_track();
        if (screen_ == Screen::UgShop) cue_speech(kTuning);
    } else if (screen_ == Screen::TrackSelect) {
        move_track((dx + dy) < 0 ? -1 : 1);
    } else if (screen_ == Screen::RaceOptions && dx != 0) {
        step_race_option(dx);
    } else if (screen_ == Screen::RaceOptions) {
        player_->move_focus(0, dy);
    } else if (screen_ == Screen::ModeSelect && dx != 0 && options_.settings().multi_track) {
        // The series of tracks takes the seventh button, so Left and Right switch the split screen page.
        split_ = !split_;
        show(Screen::ModeSelect);
    } else if (player_->move_focus(dx, dy)) {
        on_focus_changed();
    }
}

void FrontEndFlow::press_accept() {
    const int focus = player_->focus();
    const Screen before = screen_;
    player_->accept();
    const std::vector<Notification> n = player_->take_notifications();
    bool handled = false;
    for (const Notification& x : n) {
        if (x.message == message::Accept && !handled) {
            handled = true;
            on_accept(x.object_hash);
        }
    }
    // Buttons without an Accept answer in the package (Mode_N) and the track selection without a button: the code of
    // the screen reacts to the key itself (like Screen_MU_QuickRaceModeSelect 0x4b7a94).
    if (handled || screen_ != before) return;
    if (accepts_without_button(screen_))
        on_accept(0);
    else if (focus >= 0)
        on_accept(player_->package().objects[focus].hash);
    else if (screen_ == Screen::TrackSelect)
        on_accept(0);
}

// Back 0x911ab364: mode selection -> main menu (0x4b7a94), car selection -> mode selection, in the main menu log out
// after a question (0x4b35d1, then MU_UG_NewOrLoad_PC2.fng at 0x4b3399). Without a profile (test switches, no career
// data) there is nothing to log out of: ask about quitting.
void FrontEndFlow::press_back() {
    switch (screen_) {
        case Screen::MainMenu:
            if (profiles_.has_profile())
                open_question(Question::LogOut, text_of(kLogOutQuestion));
            else
                ask_quit();
            return;
        case Screen::ModeSelect:
            if (!split_) break;
            split_ = false;
            return show(Screen::ModeSelect);
        case Screen::TrackSelect:
            return leave_track_select();
        case Screen::RaceOptions:
            save_ = true;
            if (direct_options_) {
                direct_options_ = false;
                return show(Screen::ModeSelect);
            }
            return show(back_from_race_options(mode_, cars_.empty()));
        case Screen::UgStats:
            return show(stats_from_);
        case Screen::UgMagazine:
            return close_magazine();
        case Screen::UgChooseCar:
            return;  // the first car has to be chosen
        case Screen::CarSelect:
            if (!first_car_) return show(online_car_ ? Screen::OnlineMenu : Screen::ModeSelect);
            levels_ = first_levels_;  // back to player 1
            first_car_.reset();
            return show(Screen::CarSelect);
        case Screen::Tuning:
            return show(garage_.is_open() ? Screen::Garage : Screen::CarSelect);
        case Screen::Garage: {
            const std::string car = garage_.car();
            const GarageScreens::Result result = garage_.back();
            if (result == GarageScreens::Result::Leave && !garage_career_)
                car_index_ = car_after_garage(cars_, car, car_index_);
            return garage_result(result);
        }
        case Screen::UgShop:
            if (!garage_.is_open()) break;
            career_.back(screen_);  // keeps in mind that there is something to save
            return show(Screen::Garage);
        default:
            break;
    }
    if (const std::optional<Screen> to = back_to(screen_))
        show(*to);
    else if (is_career_screen(screen_))
        show(career_.back(screen_));
}

}  // namespace nfsu::frontend
