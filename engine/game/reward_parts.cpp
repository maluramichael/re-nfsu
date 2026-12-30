#include "game/reward_parts.h"

#include <algorithm>
#include <utility>

#include "core/hash.h"
#include "game/livery_shop.h"

namespace nfsu {
namespace {

constexpr int kUniqueLevel = 4;
constexpr int kFirstPerformanceCategory = 16, kLastPerformanceCategory = 24;
constexpr uint8_t kUniqueVinylGroup = 15;
constexpr int kBottomVinylLayer = kVinylMenuLayers - 1;  // slot 31

// SAMANTHA CUSTOM 1 to 10, the vinyls 0x4c7750 lets through.
constexpr const char* kSamanthaVinyls[] = {"CUSTOM1",  "CUSTOM3",  "CUSTOM4",  "CUSTOM8",  "CUSTOM12",
                                           "CUSTOM13", "CUSTOM15", "CUSTOM16", "CUSTOM18", "CUSTOM19"};

const CareerReward* part_reward(const CareerEvent& event) {
    for (const CareerReward& r : event.rewards)
        if (r.kind == 0 && r.arg == uint32_t(kUniqueLevel)) return &r;
    return nullptr;
}

const char* slot_icon(int slot) {
    switch (slot) {
        case int(CarSlot::WideBody):
            return "VISUAL_PART_WIDE_BODY_KIT";
        case int(CarSlot::Hood):
            return "VISUAL_PART_HOOD";
        case int(CarSlot::Spoiler):
            return "VISUAL_PART_SPOILER";
        default:
            return nullptr;
    }
}

// Rims of level 4 that fit the tyres of the car, per model (thumbnail) only the largest.
std::vector<BodyOffer> rim_offers(const PartsShop& shop) {
    std::vector<const CarPart*> fitting;
    for (const CarPart& p : shop.database().parts())
        if (p.slot == uint8_t(CarSlot::Wheel) && p.level == kUniqueLevel && p.car_hash == string_hash("WHEELS") &&
            p.attribute_or(car_attr::OuterRadius, 0) == shop.car().rim_outer_radius)
            fitting.push_back(&p);
    std::vector<BodyOffer> out;
    for (const CarPart* p : fitting) {
        const uint32_t model = p->attribute_or(car_attr::TextureName, 0);
        const uint32_t size = p->attribute_or(car_attr::InnerRadius, 0);
        const bool larger = std::any_of(fitting.begin(), fitting.end(), [&](const CarPart* o) {
            return o->attribute_or(car_attr::TextureName, 0) == model &&
                   o->attribute_or(car_attr::InnerRadius, 0) > size;
        });
        if (!larger) out.push_back({p, model});
    }
    return out;
}

void clear_vinyl_layer(CarPartChoices& choices, int layer) {
    set_part_choice(choices, vinyl_layer_slot(layer), 0);
    for (int c = 0; c < 4; ++c) set_part_choice(choices, vinyl_colour_slot(layer, c), 0);
}

}  // namespace

bool samantha_vinyl(const CarPart& p) {
    return p.sub == kUniqueVinylGroup &&
           std::any_of(std::begin(kSamanthaVinyls), std::end(kSamanthaVinyls),
                       [&](const char* name) { return string_hash(name) == p.part_hash; });
}

RewardGiver reward_giver(const CareerEvent& event) {
    if (event.kind == 2) return RewardGiver::Junkman;
    return event.kind == 3 && part_reward(event) ? RewardGiver::Samantha : RewardGiver::None;
}

std::vector<int> junkman_offers(const Career& career) {
    std::vector<int> out;
    for (int category = kFirstPerformanceCategory; category <= kLastPerformanceCategory; ++category)
        for (int path = 0; path < kUpgradePaths; ++path)
            if (upgrade_category(path) == category && career.part_unlocked(category, kUniqueLevel) &&
                !career.junkman()[size_t(path)])
                out.push_back(path);
    return out;
}

int reward_slot(const CareerEvent& event) {
    const CareerReward* r = part_reward(event);
    for (int slot = 1; r && slot <= int(CarSlot::Neon); ++slot)
        if (visual_price_row(slot) == int(r->value)) return slot;
    return -1;
}

std::vector<BodyOffer> samantha_offers(const PartsShop& shop, const CareerEvent& event) {
    const int slot = reward_slot(event);
    if (slot == int(CarSlot::Wheel)) return rim_offers(shop);
    std::vector<BodyOffer> out;
    const char* icon = slot_icon(slot);
    for (const CarPart& p : shop.database().parts()) {
        if (int(p.slot) != slot) continue;
        if (slot == int(CarSlot::VinylLayer)) {
            if (samantha_vinyl(p)) out.push_back({&p, string_hash("CAR_THUMB")});
        } else if (p.level == kUniqueLevel && p.car_hash == shop.car().hash() && spoiler_fits(shop.car(), p)) {
            out.push_back({&p, icon ? string_hash(icon) : 0});
        }
    }
    return out;
}

CarPartChoices with_reward_part(const PartsShop& shop, const CarPart& part) {
    CarPartChoices out = shop.installed();
    if (part.slot == uint8_t(CarSlot::VinylLayer)) {
        for (int layer = 0; layer < kVinylMenuLayers; ++layer) clear_vinyl_layer(out, layer);
        set_default_vinyl_colours(shop.database(), out, kBottomVinylLayer);
    } else if (part.slot == uint8_t(CarSlot::Hood)) {
        const std::vector<int> hood = vinyl_groups(VinylType::Hood);
        for (int layer = 0; layer < kVinylMenuLayers; ++layer) {
            const uint32_t there = part_choice(out, vinyl_layer_slot(layer));
            for (const CarPart& p : shop.database().parts())
                if (there && p.slot == uint8_t(CarSlot::VinylLayer) && p.part_hash == there &&
                    std::find(hood.begin(), hood.end(), int(p.sub)) != hood.end())
                    clear_vinyl_layer(out, layer);
        }
        clear_hood_decals(out);  // the rule of the garage, "Installing a custom hood will remove all hood decals."
    }
    set_part_choice(out, part.slot, part.part_hash);
    return out;
}

void take_reward_part(PartsShop& shop, const CarPart& part) {
    CarPartChoices parts = with_reward_part(shop, part);
    std::set<uint64_t>& owned = shop.career().garage().owned;
    owned.insert(Garage::owned_key(part.slot, part.part_hash));
    // 0x5a2620: with a spoiler that hatchbacks lack goes the third one, which every car has.
    if (part.slot == uint8_t(CarSlot::Spoiler) && part.brand_hash == string_hash("NOHATCHBACK"))
        owned.insert(Garage::owned_key(part.slot, string_hash(shop.car().name + "_STYLE03_SPOILER")));
    shop.choices() = std::move(parts);
    if (part.slot == uint8_t(CarSlot::VinylLayer)) shop.career().mark_reward_vinyl();
}

}  // namespace nfsu
