// The car lists of the menu: car selection of the quick race, CUSTOMIZE RIDE and the first career car
// (docs/frontend/autowahl.md).
#include <algorithm>
#include <string>
#include <vector>

#include "core/hash.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "frontend/icon_row.h"
#include "game/career.h"

namespace nfsu::frontend {
namespace {
constexpr int kOnlineCarLevel = 2;                              // 0x4ac1cb
constexpr uint32_t kCostLabel = 0x4f4fcc33;                     // "Cost:" (CarCost 0x4c44c0)
constexpr uint32_t kStyleLabel = 0x29011436;                    // "Style:" (0x4affab)
constexpr uint32_t kPlayerLabel[2] = {0xd87133bc, 0xd87133bd};  // "Player 1", "Player 2"
}  // namespace

// The original writes the name of the profile in every frame, on all screens over GarageMain.fng (0x4b09ed). Without a
// profile, which the original does not know (test runs), the plate names the car.
void FrontEndFlow::show_garage_name() {
    if (!background_) return;
    std::string name = profiles_.current_name();
    if (name.empty())
        for (const MenuCar& c : cars_)
            if (c.name == shown_car()) name = c.label;
    // Split screen: the plate says which player is choosing, and what.
    if (split_ && (screen_ == Screen::CarSelect || is_tuning(screen_)) && !cars_.empty()) {
        const std::string& car_name = cars_[car_index_].label;
        set_named_text(*background_, "PlayerName_P1",
                       text_of(kPlayerLabel[first_car_ ? 1 : 0]) + u": " + widen(car_name));
        return;
    }
    set_named_text(*background_, "PlayerName_P1", name);
}

// Style points of the profile (0x4aff90) and reputation of the car (0x4b0fd0) on every screen over GarageMain.fng, in
// every mode.
void FrontEndFlow::show_style() {
    const Career* c = career_.career();
    if (!c || !background_ || find_named(*background_, "Style_P1") < 0) return;
    set_named_text(*background_, "Style_P1", text_of(kStyleLabel) + u" " + widen(std::to_string(c->style_points())));
    garage_.show_reputation(*background_, shown_parts(), c->prices());
}

// The car of the career is the last one of cars_ while there is a career with a car.
void FrontEndFlow::update_career_car() {
    if (!cars_.empty() && cars_.back().kind == MenuCarKind::Career) cars_.pop_back();
    const Career* c = career_.career();
    if (c && c->active())
        for (const MenuCar& own : cars_)
            if (own.kind == MenuCarKind::Customizable && own.name == c->car()) {
                MenuCar car = own;
                car.kind = MenuCarKind::Career;
                cars_.push_back(std::move(car));
                break;
            }
    if (car_index_ >= cars_.size()) car_index_ = 0;
}

// Quick race: cars and tracks that an event of the career names as its reward are locked until it is won (IsCarUnlocked
// 0x5a1630, IsTrackUnlocked 0x5a16f0), cars with +0xc58 == 0 never (0x4bc170). With a profile that holds from the start
// as in the original; without one (test switches) only once a career has begun, otherwise everything is open. A cheat
// code opens a car for the quick race and CUSTOMIZE RIDE, not as the first car of the career (0x4c42d0).
bool FrontEndFlow::car_open(const MenuCar& car) const {
    const Career* c = career_.career();
    if (!c || (!c->active() && !profiles_.has_profile()) || car.unlock_group == 0) return true;
    return c->car_unlocked(string_hash(car.name)) || (screen_ != Screen::UgChooseCar && c->cheats().car(car.type));
}

// Only the car selection has the ready-made cars and the career car (0x4bc2f1 to 0x4bc5ad): those for style points
// from their total on (0x4bc34f), those for online races only there.
bool FrontEndFlow::offers(const MenuCar& car) const {
    if (car.kind == MenuCarKind::Customizable) return car_open(car);
    if (screen_ != Screen::CarSelect) return false;
    switch (car.kind) {
        case MenuCarKind::ReadyMade: {
            const Career* c = career_.career();
            return c && (c->style_points() >= car.style_points || c->cheats().ready_made_car(car.preset));
        }
        case MenuCarKind::Online:
            return online_car_;
        case MenuCarKind::Career:
        case MenuCarKind::Customizable:
            break;
    }
    return true;
}

MenuCarKind FrontEndFlow::car_kind() const {
    return cars_.empty() ? MenuCarKind::Customizable : cars_[car_index_].kind;
}

CarPartChoices FrontEndFlow::ride_parts() const {
    if (car_kind() == MenuCarKind::ReadyMade || car_kind() == MenuCarKind::Online) return cars_[car_index_].parts;
    const Career* c = career_.career();
    if (!c) return {};
    if (car_kind() == MenuCarKind::Career) return c->garage().career;
    const auto ride = c->garage().rides.find(car());
    return ride != c->garage().rides.end() ? ride->second : CarPartChoices{};
}

// Ready-made cars race with the engine of the factory, those for online races with level 2 everywhere (0x4ac0f0).
UpgradeSpec FrontEndFlow::ride_upgrades() const {
    UpgradeSpec spec;
    switch (car_kind()) {
        case MenuCarKind::Customizable:
            spec.level = levels_;
            break;
        case MenuCarKind::ReadyMade:
            break;
        case MenuCarKind::Online:
            spec.level.fill(kOnlineCarLevel);
            break;
        case MenuCarKind::Career:
            if (const Career* c = career_.career()) spec.level = c->levels(), spec.junkman = c->junkman();
            break;
    }
    return spec;
}

int FrontEndFlow::ride_turbo_brand() const {
    const Career* c = career_.career();
    if (!c) return 0;
    if (car_kind() == MenuCarKind::Career) return c->turbo_brand();
    if (car_kind() != MenuCarKind::Customizable) return 0;
    const auto chosen = c->garage().turbo_brands.find(car());
    return chosen != c->garage().turbo_brands.end() ? chosen->second : 0;
}

// The lists of the car selection (0x4bc170), of CUSTOMIZE RIDE (0x4c66d0) and of the first career car (0x4c42d0) leave
// locked cars out. The selection stays on the last car if the list has it.
void FrontEndFlow::setup_car_list() {
    update_career_car();
    choosable_.clear();
    const bool buying = screen_ == Screen::UgChooseCar;
    for (size_t i = 0; i < cars_.size(); ++i)
        if (offers(cars_[i]) && (!buying || float(cars_[i].price) <= career_.career()->cash())) choosable_.push_back(i);
    if (choosable_.empty())
        for (size_t i = 0; i < cars_.size(); ++i)
            if (cars_[i].kind == MenuCarKind::Customizable) choosable_.push_back(i);
    // The cars for online races come before all others (0x4bc4ab).
    std::stable_partition(choosable_.begin(), choosable_.end(),
                          [&](size_t i) { return cars_[i].kind == MenuCarKind::Online; });
    const bool listed = std::find(choosable_.begin(), choosable_.end(), car_index_) != choosable_.end();
    if (buying || !listed) car_index_ = choosable_.empty() ? 0 : choosable_.front();
    show_car();
}

void FrontEndFlow::step_car(int dx) {
    if (choosable_.empty() || dx == 0) return;
    const size_t at = size_t(std::find(choosable_.begin(), choosable_.end(), car_index_) - choosable_.begin());
    // The lists end on both sides (0x4bd0f0, 0x4c69f0, 0x4c4570).
    if (dx < 0 ? at == 0 : at + 1 >= choosable_.size()) {
        if (!sounds_.empty()) sounds_.pop_back();  // that of the key
        return;
    }
    car_index_ = choosable_[dx < 0 ? at - 1 : at + 1];
    show_car();
}

void FrontEndFlow::show_car() {
    if (screen_ == Screen::CarSelect || screen_ == Screen::RideSelect || screen_ == Screen::UgChooseCar) {
        // Hinweise der Demo-Fassung und der Hilfe-Knopf bleiben aus. The lists hold no locked car, so no lock either.
        for (const char* n :
             {"DemoDiscPrompt", "HelpIcon", "font_arial", "LockedIcon", "locked_icon", "gradient32x3", "bla bla"})
            hide_prefixed(*player_, n);
        // Row of makers and logo of the model (0x4bc170, 0x4c6970, 0x4c2b00).
        const ThumbNames names = screen_ == Screen::UgChooseCar ? ThumbNames{} : ThumbNames{"car_thumb", "car_thumb3"};
        IconList makers;
        for (const size_t i : choosable_) {
            if (i == car_index_) makers.selected = makers.textures.size();
            makers.textures.push_back(feng_hash("CARSELECT_MANUFACTURER_" + cars_[i].maker));
            makers.still.push_back(cars_[i].still);
        }
        show_thumbs(*player_, names, makers);
        player_->set_texture(object("SecondaryCarLogo"), feng_hash("SECONDARY_LOGO_" + car()));
        if (!cars_.empty())
            player_->set_label(object("SelectCar"), string_hash("BRAND_NAME_" + cars_[car_index_].maker));
    }
    const bool rides = screen_ == Screen::CarSelect || screen_ == Screen::RideSelect;
    if (rides && car_kind() == MenuCarKind::Customizable) load_levels(car());
    if (screen_ == Screen::CarSelect && bar_) update_bar();
    if (screen_ == Screen::UgChooseCar && !cars_.empty()) {
        // CarCost: Beschriftung "Cost:" und Kaufpreis (0x4c44c0, Format "%s %d" 0x6c7900).
        const std::u16string cost = text_of(kCostLabel) + u" " + widen(std::to_string(cars_[car_index_].price));
        set_named_text(*player_, "CarCost", cost);
        if (background_) show_bank(*background_, bank_format(language_), career_.career()->cash());
    }
    show_garage_name();
}

GarageView FrontEndFlow::car_view() const {
    return screen_ == Screen::Garage     ? garage_.view()
           : screen_ == Screen::UgReward ? reward_.view()
                                         : GarageView::Orbit;
}

}  // namespace nfsu::frontend
