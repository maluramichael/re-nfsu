#include "frontend/reward_screens.h"

#include <utility>

#include "core/hash.h"
#include "core/log.h"
#include "frontend/feng_text.h"
#include "frontend/icon_row.h"

namespace nfsu::frontend {
namespace {

// Picture and name of a performance path (0x4c6cb0 fills the row from the same names as the garage).
struct PathText {
    int path;
    const char* icon;
    uint32_t name;
};
constexpr PathText kPaths[] = {
    {0, "PERFORMANCE_WEIGHT_REDUCTION", 0x658c4f84},  // "Weight Reduction Kits"
    {1, "PERFORMANCE_SUSPENSION", 0x674389a7},        // "Suspension Package"
    {2, "PERFORMANCE_ENGINE", 0xbce3a657},            // "Engine / Exhaust Package"
    {3, "PERFORMANCE_TURBO", 0x0db62de8},             // "Turbo Package"
    {4, "PERFORMANCE_NITROUS", 0x49cb9b30},           // "Nitrous Oxide"
    {5, "PERFORMANCE_ECU", 0xd3f2cf84},               // "E.C.U. & Fuel System"
    {6, "PERFORMANCE_TRANSMISSION", 0xa4f13384},      // "Drivetrain Packages"
    {7, "PERFORMANCE_TIRES", 0x88243aa3},             // "Tires"
    {8, "PERFORMANCE_BRAKES", 0x549c1021},            // "Brake Kits"
};

const PathText* path_text(int path) {
    for (const PathText& t : kPaths)
        if (t.path == path) return &t;
    return nullptr;
}

}  // namespace

bool RewardScreens::open(Career& career, const CareerEvent& event, std::unique_ptr<PartsShop> shop) {
    close();
    career_ = &career;
    shop_ = std::move(shop);
    giver_ = reward_giver(event);
    if (giver_ == RewardGiver::Junkman) paths_ = junkman_offers(career);
    if (giver_ == RewardGiver::Samantha && shop_) parts_ = samantha_offers(*shop_, event);
    intro_ = true;
    if (count() > 0) return true;
    close();
    return false;
}

void RewardScreens::close() {
    career_ = nullptr;
    shop_.reset();
    giver_ = RewardGiver::None;
    paths_.clear();
    parts_.clear();
    index_ = 0;
    intro_ = false;
}

const char* RewardScreens::package() const {
    return giver_ == RewardGiver::Junkman ? "MU_UG_JunkmanGiveth.fng" : "MU_UG_SamanthaGiveth.fng";
}

int RewardScreens::path() const {
    return index_ < paths_.size() ? paths_[index_] : -1;
}

const CarPart* RewardScreens::part() const {
    return index_ < parts_.size() ? parts_[index_].part : nullptr;
}

void RewardScreens::setup(PackagePlayer& page, const LanguageTable& language) {
    const int select = find_named(page, "mouse_over_select");
    page.set_enabled(select, !intro_);
    page.set_focus(find_named(page, "button"));
    show(page, language);
}

// 0x4c74d0: the first Accept takes the text and its button away and leaves the row.
void RewardScreens::end_intro(PackagePlayer& page) {
    intro_ = false;
    for (const char* group : {"BorderFade", "blue_menu_backing", "button"}) show_named(page, group, intro_);
    page.set_enabled(find_named(page, "button"), intro_);
    const int select = find_named(page, "mouse_over_select");
    page.set_enabled(select, !intro_);
    page.set_focus(select);
}

bool RewardScreens::move(int dx, PackagePlayer& page, const LanguageTable& language) {
    if (intro_ || dx == 0 || (dx < 0 ? index_ == 0 : index_ + 1 >= count())) return false;
    index_ += size_t(dx < 0 ? -1 : 1);
    show(page, language);
    return true;
}

void RewardScreens::show(PackagePlayer& page, const LanguageTable& language) {
    std::vector<uint32_t> icons;
    if (giver_ == RewardGiver::Junkman) {
        for (const int p : paths_) icons.push_back(path_text(p) ? string_hash(path_text(p)->icon) : 0);
        const PathText* text = path_text(path());
        set_named_text(page, "JunkmanUpgradeName", text ? language_text(language, text->name, u"") : std::u16string());
    } else {
        for (const BodyOffer& o : parts_) icons.push_back(o.icon);
        set_named_text(page, "UniqueType", part() ? widen(part()->name) : std::u16string());
    }
    show_thumbs(page, {"car_thumb"}, {icons, index_, {}});
}

void RewardScreens::take() {
    if (!career_) return;
    if (giver_ == RewardGiver::Junkman) {
        career_->take_junkman(path());
        log_line("Career: Junkman part for path %d", path());
    } else if (shop_ && part()) {
        take_reward_part(*shop_, *part());
        log_line("Career: unique part %s, slot %d", part()->name.c_str(), int(part()->slot));
    }
}

CarPartChoices RewardScreens::preview() const {
    if (shop_ && part()) return with_reward_part(*shop_, *part());
    return career_ ? career_->garage().career : CarPartChoices();
}

GarageView RewardScreens::view() const {
    if (!part() || intro_) return GarageView::Orbit;
    switch (CarSlot(part()->slot)) {
        case CarSlot::Hood:
            return GarageView::Hood;
        case CarSlot::Spoiler:
            return GarageView::Spoiler;
        case CarSlot::Wheel:
            return GarageView::Wheel;
        case CarSlot::VinylLayer:
            return GarageView::Side;
        default:
            return GarageView::Orbit;
    }
}

}  // namespace nfsu::frontend
