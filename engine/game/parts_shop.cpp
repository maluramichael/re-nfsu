#include "game/parts_shop.h"

#include "core/hash.h"

namespace nfsu {
namespace {
// Felgenmarken liegen als Teile im Slot 118 (WHEEL_MANUFACTURER, Slotnamen Speed.exe 0x6f0970).
constexpr uint8_t kRimBrandSlot = 118;
// Wagen ohne Platz für die großen Spoiler (Heckklappe): CarTypeInfo-Index 0, 1 und 5 (0x507540, "NOHATCHBACK").
bool is_hatchback(int car_index) {
    return car_index == 0 || car_index == 1 || car_index == 5;
}
}  // namespace

uint8_t category_slot(PartCategory category) {
    switch (category) {
        case PartCategory::FrontBumper:
            return uint8_t(CarSlot::FrontBumper);
        case PartCategory::RearBumper:
            return uint8_t(CarSlot::RearBumper);
        case PartCategory::Skirt:
            return uint8_t(CarSlot::Skirt);
        case PartCategory::Spoiler:
            return uint8_t(CarSlot::Spoiler);
        case PartCategory::Hood:
            return uint8_t(CarSlot::Hood);
        case PartCategory::Roof:
            return uint8_t(CarSlot::Roof);
        case PartCategory::Neon:
            return uint8_t(CarSlot::Neon);
        case PartCategory::Headlight:
            return uint8_t(CarSlot::Headlight);
        case PartCategory::Brakelight:
            return uint8_t(CarSlot::Brakelight);
        case PartCategory::MufflerTip:
            return uint8_t(CarSlot::Exhaust);
        case PartCategory::WindowTint:
            return uint8_t(CarSlot::WindowTint);
        case PartCategory::Rims:
            return uint8_t(CarSlot::Wheel);
        case PartCategory::Paint:
            return uint8_t(CarSlot::BasePaint);
    }
    return 0;
}

int visual_price_row(int slot) {
    switch (slot) {
        case 1:  // Frontstoßstange
            return 9;
        case 2:  // Heckstoßstange
            return 11;
        case 6:  // Breitbau
            return 15;
        case 7:  // Dach
            return 13;
        case 8:  // Haube
            return 12;
        case 10:  // Schweller
            return 5;
        case 11:  // Spoiler
            return 8;
        case 13:  // Scheinwerfer
            return 6;
        case 14:  // Rückleuchten
            return 10;
        case 15:  // Auspuffendrohr
            return 2;
        case 17:  // Felgen
            return 3;
        case 30:  // Lack
            return 0;
        case 31:  // Vinyls, vier Ebenen
        case 32:
        case 33:
        case 34:
            return 7;
        case 115:  // Scheibentönung
            return 4;
        case 116:  // Neon
            return 14;
        default:
            return -1;
    }
}

uint32_t paint_finish(int index) {
    return string_hash(index == 1 ? "METAL" : index == 2 ? "PEARL" : "GLOSS");
}

std::vector<const CarPart*> PartsShop::rim_brands() const {
    std::vector<const CarPart*> out;
    for (const CarPart& p : db_.parts())
        if (p.slot == kRimBrandSlot) out.push_back(&p);
    return out;
}

ShopItem PartsShop::item(const CarPart& p) const {
    ShopItem out;
    out.part = &p;
    out.level = p.level;
    // Das Serienteil steht nicht im Spielstand: Level 0 im eigenen Auto, bei Tönung und Neon der Eintrag "Stock"/"No".
    // Beim Lack ist es der Vorgabelack: ihn zeigt das Auto ohne Wahl.
    out.choice = p.level == 0 || p.name == kDefaultCarPaint ? 0 : p.part_hash;
    const int row = visual_price_row(p.slot);
    out.locked = !career_.part_unlocked(row, p.level);
    if (career_mode_ && out.choice && !career_.garage().owned.count(Garage::owned_key(p.slot, p.part_hash)))
        out.price = career_.part_price(row, p.level);
    return out;
}

std::vector<ShopItem> PartsShop::items(PartCategory category, uint32_t brand) const {
    const uint8_t slot = category_slot(category);
    const uint32_t car_hash = car_.hash();
    std::vector<ShopItem> own, shared;
    for (const CarPart& p : db_.parts()) {
        if (p.slot != slot) continue;
        const bool mine = p.car_hash == car_hash;
        bool take = false;
        switch (category) {
            case PartCategory::Paint:
                take = p.brand_hash == brand;
                break;
            case PartCategory::Neon:
            case PartCategory::WindowTint:
                take = true;  // nur geteilte Teile, auch "No Neon" und "WINDOW TINT STOCK" (0x507540, Fälle 9, 10)
                break;
            case PartCategory::Rims: {
                // Zubehörfelgen der Marke in der Reifengröße des Autos (GarageRimsBrowser 0x50e7c0 vergleicht
                // OUTER_RADIUS mit CarTypeInfo +0xdc), dazu das Serienrad.
                uint32_t outer = 0;
                take = mine || (p.car_hash == string_hash("WHEELS") && p.brand_hash == brand &&
                                p.attribute(car_attr::OuterRadius, outer) && outer == car_.rim_outer_radius);
                break;
            }
            case PartCategory::MufflerTip:
                take = mine || p.car_hash == string_hash("EXHAUST");
                break;
            default:
                take = mine;
                break;
        }
        if (!take) continue;
        // Stufe 4 sind die Einzelstücke aus den Junkman- und Samantha-Preisen; nur besessene werden gezeigt (nicht
        // nachgebaut, also nie). Spoiler "NOHATCHBACK" fehlen bei den Schrägheckwagen.
        const bool owned = career_.garage().owned.count(Garage::owned_key(slot, p.part_hash)) != 0;
        if (p.level >= 4 && !owned) continue;
        if (category == PartCategory::Spoiler && is_hatchback(car_.index) && p.brand_hash == string_hash("NOHATCHBACK"))
            continue;
        // CUSTOMIZE RIDE: Teile über Stufe 1 nur mit Besitz oder nach dem Finale (0x507540, Zweig [0x745e40] == 2).
        if (!career_mode_ && category != PartCategory::Paint && p.level > 1 && !owned && !career_.finished()) continue;
        (mine ? own : shared).push_back(item(p));
    }
    own.insert(own.end(), shared.begin(), shared.end());
    return own;
}

const CarPartChoices& PartsShop::installed() const {
    return const_cast<PartsShop*>(this)->choices();
}

CarPartChoices& PartsShop::choices() {
    return career_mode_ ? career_.garage().career : career_.garage().rides[car_.name];
}

bool PartsShop::is_installed(const ShopItem& item) const {
    return item.part && part_choice(installed(), item.part->slot) == item.choice;
}

CarPartChoices PartsShop::preview(const ShopItem& item) const {
    CarPartChoices out = installed();
    if (item.part) set_part_choice(out, item.part->slot, item.choice);
    return out;
}

Purchase PartsShop::install(const ShopItem& item) {
    if (!item.part || item.locked) return Purchase::Locked;
    Purchase result = Purchase::Installed;
    if (item.price > 0) {
        if (!career_.spend(item.price)) return Purchase::NoMoney;
        result = Purchase::Bought;
    }
    if (career_mode_ && item.choice) career_.garage().owned.insert(Garage::owned_key(item.part->slot, item.choice));
    set_part_choice(choices(), item.part->slot, item.choice);
    return result;
}

}  // namespace nfsu
