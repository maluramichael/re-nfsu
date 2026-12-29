// Which car and which parts the bars for acceleration, top speed and handling stand for on each screen
// (performance_bars.h, docs/module-garage.md "Performance bars").
#include <algorithm>
#include <string>

#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "frontend/performance_bars.h"
#include "game/career.h"

namespace nfsu::frontend {
namespace {
constexpr int kShownPaths = 9, kShownLevel = 2;  // 0x4bc830
}  // namespace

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
    return shown_upgrades().level[size_t(kBrakePath)];
}

void FrontEndFlow::show_performance() {
    if (!ratings_ || !background_ || background_->package().name.find("GarageMain") == std::string::npos) return;
    const bool stats_page = player_->package().name.find("MU_PerformanceStats") != std::string::npos;
    const std::string name = screen_ == Screen::Garage ? garage_.rated_car() : shown_car();
    if (name.empty()) return;

    const UpgradeSpec installed = shown_upgrades();
    const CarPerformance now = ratings_->performance(name, installed);
    if (is_performance_shop(screen_)) {
        // Our list of the paths is one page for two of the original: the bars of the garage show the car as it is,
        // their markers and the fields at the top the level looked at. The brand page has the bars with the markers.
        UpgradeSpec looked_at = installed;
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

}  // namespace nfsu::frontend
