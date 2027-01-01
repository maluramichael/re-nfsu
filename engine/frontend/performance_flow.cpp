// The page with the performance levels outside the career. Which car and which parts the bars for acceleration, top
// speed and handling stand for on each screen (performance_bars.h, docs/module-garage.md "Performance bars").
#include <algorithm>
#include <string>
#include <utility>

#include "frontend/feng_renderer.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "frontend/performance_bars.h"
#include "frontend/tuning_rows.h"
#include "game/career.h"

namespace nfsu::frontend {
namespace {
constexpr int kShownPaths = 9, kShownLevel = 2;  // 0x4bc830
}  // namespace

void FrontEndFlow::load_levels(const std::string& car) {
    const Career* c = career_.career();
    if (!c) return;  // the levels chosen so far go for every car
    const auto stored = c->garage().ride_levels.find(car);
    levels_ = stored == c->garage().ride_levels.end() ? PerformanceLevels{} : stored->second;
}

UpgradeSpec FrontEndFlow::shown_upgrades() const {
    UpgradeSpec spec;
    if (screen_ == Screen::UgChooseCar) return spec;  // a new career starts without parts
    const Career* c = career_.career();
    const bool career_car = is_performance_shop(screen_) || screen_ == Screen::UgReward ||
                            (screen_ == Screen::Garage && garage_.career_mode());
    if (career_car && c) {
        spec.level = c->levels();
        spec.junkman = c->junkman();
        return spec;
    }
    spec = ride_upgrades();
    // An oddity of the original: the list gives every ready-made Celica the parts of the one for online races
    // (0x4bc830), so the bars of the Mystikal car promise more than it has in the race.
    if (car_kind() == MenuCarKind::ReadyMade && car() == "CELICA")
        std::fill_n(spec.level.begin(), kShownPaths, kShownLevel);
    return spec;
}

int FrontEndFlow::shown_brake_level() const {
    // The shop previews the brake disc of the level looked at (PreviewPhysicsUpgrade 0x5046d0).
    if (is_performance_shop(screen_) && career_.shop().path() == kBrakePath) return career_.shop().level();
    if (is_tuning(screen_) && tuning_.path() == kBrakePath) return tuning_.level();
    return shown_upgrades().level[size_t(kBrakePath)];
}

int FrontEndFlow::shown_engine_level() const {
    return shown_upgrades().level[2];  // kEnginePath of GameCareer
}

void FrontEndFlow::show_performance() {
    if (!ratings_ || !background_ || background_->package().name.find("GarageMain") == std::string::npos) return;
    const bool stats_page = player_->package().name.find("MU_PerformanceStats") != std::string::npos;
    const std::string name = screen_ == Screen::Garage ? garage_.rated_car() : shown_car();
    if (name.empty()) return;

    const UpgradeSpec installed = shown_upgrades();
    const CarPerformance now = ratings_->performance(name, installed);
    if (is_performance_shop(screen_) || is_tuning(screen_)) {
        // Our list of the paths is one page for two of the original: the bars of the garage show the car as it is,
        // their markers and the fields at the top the level looked at. The brand page has the bars with the markers.
        UpgradeSpec looked_at = installed;
        if (is_tuning(screen_))
            looked_at.level[size_t(tuning_.path())] = tuning_.level();
        else
            looked_at.level[size_t(career_.shop().path())] = career_.shop().level();
        const CarPerformance preview = ratings_->performance(name, looked_at);
        show_garage_bars(*background_, now, &preview);
        show_named(*background_, "Stats", !stats_page);  // message 0x2401cd38
        if (stats_page) show_stat_fields(*player_, preview);
        return;
    }
    show_garage_bars(*background_, now);
    show_named(*background_, "Stats", !stats_page);  // message 0x2401cd38
    if (stats_page) show_stat_fields(*player_, now);
}

void FrontEndFlow::show_tuning() {
    if (screen_ == Screen::TuningBrand) {
        tuning_.brands().show(*player_, language_);
        if (middle_) tuning_.brands().show_arrows(*middle_);
        return;
    }
    tuning_.show(*player_, levels_);
    show_car();
}

// Up and down choose the path, left and right look at the next level in this direction that the page has.
void FrontEndFlow::move_tuning(int dx, int dy) {
    if (screen_ == Screen::TuningBrand) {
        tuning_.brands().move(dx + dy);
    } else if (dy != 0) {
        tuning_.move_row(dy, levels_);
    } else if (dx != 0) {
        for (int level = tuning_.level() + dx; level >= 0 && level <= kUpgradeLevels; level += dx) {
            if (!garage_.offers_upgrade(tuning_.path(), level)) continue;
            tuning_.look_at(tuning_.row(), level);
            break;
        }
    }
    show_tuning();
}

// As in the career, but nothing is paid: a level leads to its brands and they to the question, stock at once to the
// question (Speed.exe 1.4, 0x50b2d0, 0x50bb70). true: key C in the car list opened the page and the level is fitted, so
// it goes on with this car.
bool FrontEndFlow::accept_tuning() {
    if (screen_ == Screen::Tuning) {
        const Career* c = career_.career();
        const bool fitted = tuning_.level() == levels_[size_t(tuning_.path())];
        if (garage_.is_open()) {
            if (const auto refusal = tuning_.refusal(levels_, c && c->finished())) {
                open_notice(*refusal, kOkLabel);
                return false;
            }
        } else if (fitted) {
            return true;
        }
        tuning_.brands().open(packages_for(career_.part_packages(), tuning_.path(), tuning_.level()));
        if (!tuning_.brands().brands().empty()) {
            show(Screen::TuningBrand);
            return false;
        }
    }
    open_question(Question::PerformancePart, text_of(question_text::kInstallPart));
    if (dialog_) dialog_->set_focus(find_named(*dialog_, "button1"));
    return false;
}

// The brand of a turbo stays with the car and picks its sound (0x50be93). Unlike a purchase in the career it opens no
// decals. Stock keeps the brand of the last turbo.
void FrontEndFlow::fit_part() {
    if (!is_tuning(screen_)) {
        career_.take_part(language_, garage_.part_database().get());
        show(Screen::UgShop);
        return;
    }
    levels_[size_t(tuning_.path())] = tuning_.level();
    const int brand = tuning_.brands().brand();
    if (Career* c = career_.career()) {
        // The levels of CUSTOMIZE RIDE belong to their car (0x5047db); keep them in the save.
        if (car_kind() == MenuCarKind::Customizable) {
            c->garage().ride_levels[garage_.is_open() ? garage_.car() : car()] = levels_;
            save_ = true;
        }
        if (tuning_.path() == kTurboPath && brand != 0) {
            c->garage().turbo_brands[garage_.is_open() ? garage_.car() : car()] = brand;
            save_ = true;
        }
    }
    show(Screen::Tuning);
}

// The row and the level of the field Upgrade_<level>_<row> under the pointer.
static std::optional<std::pair<int, int>> part_field(const MenuMouse& mouse, const PackagePlayer& page) {
    for (int row = 0; row < 9; ++row)
        for (int level = 0; level <= kUpgradeLevels; ++level)
            if (mouse.in_rect(page, "Upgrade_" + std::to_string(level) + "_" + std::to_string(row + 1)))
                return std::pair(row, level);
    return std::nullopt;
}

// Nine paths with a field per level (our own page, career_shop.h): a click looks at that level, one on the level that
// is already chosen takes it. The original covers the whole page with "mouse_over_select".
std::optional<MenuKey> FrontEndFlow::point_parts(const MenuMouse& mouse) {
    const auto field = mouse.clicked() ? part_field(mouse, *player_) : std::nullopt;
    if (!field) return std::nullopt;
    const auto [row, level] = *field;
    if (screen_ == Screen::UgShop) {
        if (career_.shop().row() == row && career_.shop().level() == level) return MenuKey::Accept;
        career_.look_at_part(row, level);
        career_.move(screen_, 0, 0, *player_, background_.get(), language_);
        cue_speech(kTuning);
    } else {
        const int path = kTuningPath[row];
        if (tuning_.row() == row && tuning_.level() == level) {
            // A click on the fitted level does nothing (Accept on the fitted level is the key's business).
            return level == levels_[size_t(path)] ? std::nullopt : std::optional(MenuKey::Accept);
        }
        if (!garage_.offers_upgrade(path, level)) return std::nullopt;
        tuning_.look_at(row, level);
        show_tuning();
    }
    cue_key(UiSound::Right);
    return std::nullopt;
}

}  // namespace nfsu::frontend
