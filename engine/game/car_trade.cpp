#include "game/car_trade.h"

#include <algorithm>

#include "core/hash.h"
#include "game/parts_shop.h"
#include "physics/ground.h"
#include "physics/vehicle.h"

namespace nfsu {
namespace {

constexpr float kCashPerPoint = 3500.0f;                     // 0x6cc92c, 0x6ccdd8
constexpr float kMeasureMin = 140.0f, kMeasureMax = 771.0f;  // 0x6f0d58, 0x6f0d5c
constexpr int kBodyVinyls = 5;                               // <CAR>_BODY_1..5

enum class Carry {
    Keep,      // fits every car
    SamePart,  // the part of the new car with the same level and number
    Zone,      // decal area: the same area and layout on the new car
    Vinyl,     // stays, except the body vinyls that every car has of its own
    Drop,      // the new car keeps its stock part
};

Carry carry_rule(int slot) {
    switch (slot) {
        case 1:
        case 2:
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
        case 13:
        case 14:
            return Carry::SamePart;
        case 15:  // exhaust tip and rims: our lists hold aftermarket parts only, stock is no entry
        case 17:
        case 30:
        case 75:
        case 99:
        case 100:
        case 107:
        case 108:
        case 115:
        case 116:
            return Carry::Keep;
        default:
            break;
    }
    if (slot >= 19 && slot <= 29) return Carry::Zone;
    if (slot >= 31 && slot <= 34) return Carry::Vinyl;
    const bool colour = slot >= 37 && slot <= 57;
    const bool decal = (slot >= 59 && slot <= 67) || (slot >= 83 && slot <= 88) || (slot >= 91 && slot <= 96);
    return colour || decal ? Carry::Keep : Carry::Drop;
}

const CarPart* find_part(const CarPartDatabase& db, uint32_t car, int slot, uint32_t part_hash) {
    for (const CarPart& p : db.parts())
        if (p.slot == slot && p.car_hash == car && p.part_hash == part_hash) return &p;
    return nullptr;
}

// The part of the car in the slot and level of another part, with the number sub.
const CarPart* same_part(const CarPartDatabase& db, uint32_t car, const CarPart& like, int sub) {
    for (const CarPart& p : db.parts())
        if (p.slot == like.slot && p.car_hash == car && p.level == like.level && p.sub == sub) return &p;
    return nullptr;
}

// Value of a body vinyl in our lists (its attribute TEXTURE_NAME), 0 = the car has none with this number.
uint32_t body_vinyl(const CarPartDatabase& db, const std::string& car, int number) {
    const uint32_t hash = string_hash(car + "_BODY_" + std::to_string(number));
    for (const CarPart& p : db.parts())
        if (p.slot == uint8_t(CarSlot::VinylLayer) && p.part_hash == hash)
            return p.attribute_or(car_attr::TextureName, 0);
    return 0;
}

// Installed parts follow 0x57fb80. The list of bought parts is kept by level and number in the original (0x5a34d0), so
// the rule for spoilers on hatchbacks does not touch it.
enum class PartList { Installed, Bought };

struct Swap {
    const CarPartDatabase* parts;
    const CarTypeInfo *from, *to;
    PartList list;
};

// The value for the slot on the new car, 0 = stock.
uint32_t carry_over(const Swap& swap, int slot, uint32_t value) {
    const CarPartDatabase& db = *swap.parts;
    const CarTypeInfo &from = *swap.from, &to = *swap.to;
    switch (carry_rule(slot)) {
        case Carry::Keep:
            return value;
        case Carry::SamePart: {
            const CarPart* old = find_part(db, from.hash(), slot, value);
            if (!old) return 0;
            // From a saloon to a hatchback the original always takes number 1 of the level (0x57fde1), on level 1 a
            // spoiler its own parts list hides there.
            const bool first = swap.list == PartList::Installed && slot == int(CarSlot::Spoiler) &&
                               is_hatchback(to.index) && !is_hatchback(from.index);
            const CarPart* mine = same_part(db, to.hash(), *old, first ? 1 : old->sub);
            return mine ? mine->part_hash : 0;
        }
        case Carry::Zone: {
            const CarPart* old = find_part(db, from.hash(), slot, value);
            if (!old) return 0;
            for (const CarPart& p : db.parts())
                if (p.slot == slot && p.car_hash == to.hash() && p.name == old->name) return p.part_hash;
            return 0;
        }
        case Carry::Vinyl:
            for (int n = 1; n <= kBodyVinyls; ++n)
                if (value == body_vinyl(db, from.name, n)) return body_vinyl(db, to.name, n);
            return value;
        case Carry::Drop:
            break;
    }
    return 0;
}

const CarTypeInfo* find_type(const std::vector<CarTypeInfo>& cars, const std::string& name) {
    const auto it = std::find_if(cars.begin(), cars.end(), [&](const CarTypeInfo& c) { return c.name == name; });
    return it != cars.end() ? &*it : nullptr;
}

}  // namespace

float CarRatings::rating(const std::string& car, const std::array<int, 11>& levels,
                         const std::array<bool, 11>& junkman) const {
    UpgradeSpec spec;
    spec.level = levels;
    spec.junkman = junkman;
    const FlatGround ground;
    const Vehicle vehicle(upgraded(find_car_info(cars_, car), spec), ground);
    return (vehicle.performance_measure() - kMeasureMin) * 10.0f / (kMeasureMax - kMeasureMin);
}

CarPerformance CarRatings::performance(const std::string& car, const UpgradeSpec& spec) const {
    return car_performance(find_car_info(cars_, car), spec, limits_);
}

int trade_cost(float old_rating, float new_rating) {
    return int((old_rating - new_rating) * -kCashPerPoint);
}

CarPartChoices carry_over_parts(const CarPartDatabase& db, const CarTypeInfo& from, const CarTypeInfo& to,
                                const CarPartChoices& parts) {
    CarPartChoices out;
    const Swap swap{&db, &from, &to, PartList::Installed};
    for (const auto& [slot, value] : parts) set_part_choice(out, slot, carry_over(swap, slot, value));
    return out;
}

std::vector<TradeOffer> trade_offers(const Career& career, const CarPartDatabase& db,
                                     const std::vector<CarTypeInfo>& cars, const CarRatings& ratings) {
    std::vector<TradeOffer> out;
    const CarTypeInfo* mine = find_type(cars, career.car());
    if (!mine) return out;
    const float old_rating = ratings.rating(mine->name, career.levels(), career.junkman());
    for (const CarTypeInfo& c : cars) {
        if (c.usage != 0 || c.geometry_path.empty() || c.name == mine->name || !career.car_unlocked(c.hash())) continue;
        out.push_back({c, trade_cost(old_rating, ratings.rating(c.name, career.levels(), career.junkman())),
                       carry_over_parts(db, *mine, c, career.garage().career)});
    }
    return out;
}

bool trade_career_car(Career& career, const CarPartDatabase& db, const std::vector<CarTypeInfo>& cars,
                      const TradeOffer& offer) {
    const CarTypeInfo* mine = find_type(cars, career.car());
    if (!mine || float(offer.cost) > career.cash()) return false;
    // The list of the original has no car in it, ours holds part hashes: add the same parts of the new car. The old
    // entries stay, so trading back finds them again.
    std::set<uint64_t>& owned = career.garage().owned;
    const std::set<uint64_t> before = owned;
    const Swap swap{&db, mine, &offer.car, PartList::Bought};
    for (const uint64_t key : before) {
        const uint8_t slot = uint8_t(key >> 32);
        if (const uint32_t value = carry_over(swap, slot, uint32_t(key))) owned.insert(Garage::owned_key(slot, value));
    }
    career.trade_car(offer.car.name, offer.cost, offer.parts);
    return true;
}

}  // namespace nfsu
