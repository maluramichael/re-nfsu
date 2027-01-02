#include "game/parts_shop.h"

#include <algorithm>

#include "core/hash.h"

namespace nfsu {
namespace {
// Felgenmarken liegen als Teile im Slot 118 (WHEEL_MANUFACTURER, Slotnamen Speed.exe 0x6f0970).
constexpr uint8_t kRimBrandSlot = 118;
// Zeile der Preisliste für Farben und für das Endrohr.
constexpr int kPaintRow = 0, kExhaustRow = 2;
// Leistungspfade mit eigenem Sichtteil: Motor und Bremsen (career.h).
}  // namespace

bool is_hatchback(int car_index) {
    return car_index == 0 || car_index == 1 || car_index == 5;
}

bool spoiler_fits(const CarTypeInfo& car, const CarPart& part) {
    return part.slot != uint8_t(CarSlot::Spoiler) || !is_hatchback(car.index) ||
           part.brand_hash != string_hash("NOHATCHBACK");
}

void clear_hood_decals(CarPartChoices& choices) {
    set_part_choice(choices, uint8_t(CarSlot::DecalHood), 0);
    for (int k = 0; k < 8; ++k) set_part_choice(choices, uint8_t(int(CarSlot::DecalTexture) + k), 0);
}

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
        case PartCategory::WideBody:
            return uint8_t(CarSlot::WideBody);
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
            return kPaintRow;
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

uint8_t paint_slot(PaintArea area) {
    switch (area) {
        case PaintArea::Body:
            return uint8_t(CarSlot::BasePaint);
        case PaintArea::Rims:
            return uint8_t(CarSlot::PaintRim);
        case PaintArea::Spoiler:
            return uint8_t(CarSlot::PaintSpoiler);
        case PaintArea::Engine:
            return uint8_t(CarSlot::PaintEngine);
        case PaintArea::Calipers:
            return uint8_t(CarSlot::PaintBrake);
        case PaintArea::Muffler:
            return uint8_t(CarSlot::PaintExhaust);
    }
    return 0;
}

uint32_t vinyl_colour_brand() {
    return string_hash("VINYL");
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
    out.slot = p.slot;
    out.level = p.level;
    // Das Serienteil steht nicht im Spielstand: Level 0 im eigenen Auto, bei Tönung und Neon der Eintrag "Stock"/"No".
    out.choice = p.level == 0 ? 0 : p.part_hash;
    const int row = visual_price_row(p.slot);
    out.locked = !career_.part_offered(row, p.level);
    if (career_mode_ && out.choice && !career_.garage().owned.count(Garage::owned_key(p.slot, p.part_hash)))
        out.price = out.tag = career_.part_price(row, p.level);
    return out;
}

bool PartsShop::colour_level_bought(int level) const {
    return career_.garage().paint_level_bought(level) || career_.finished() ||
           (!career_mode_ && career_.cheats().visual_level(level));  // 0x4d8270
}

// IsPaintLocked 0x4d7eb0: Stufe 3 gibt auch Stufe 2 frei. CUSTOMIZE RIDE zeigt nur gekaufte Stufen (0x4d8440).
bool PartsShop::colour_level_open(int level) const {
    if (level < 2) return true;
    const bool unlocked = career_.part_offered(kPaintRow, level) || (level == 2 && career_.part_unlocked(kPaintRow, 3));
    return unlocked && (career_mode_ || colour_level_bought(level));
}

std::vector<ShopItem> PartsShop::colours(uint32_t group, uint8_t slot) const {
    std::vector<ShopItem> out;
    for (const CarPart& p : db_.parts()) {
        if (p.slot != uint8_t(CarSlot::BasePaint) || p.brand_hash != group || p.level >= 4) continue;
        ShopItem i;
        i.part = &p;
        i.slot = slot;
        i.level = p.level;
        // Beim Grundlack ist der Vorgabelack die Serie: ihn zeigt das Auto ohne Wahl.
        i.choice = slot == uint8_t(CarSlot::BasePaint) && p.name == kDefaultCarPaint ? 0 : p.part_hash;
        i.locked = !colour_level_open(p.level);
        i.buy_level = career_mode_ && !i.locked && !colour_level_bought(p.level);
        if (i.buy_level) i.tag = career_.part_price(kPaintRow, p.level);
        out.push_back(i);
    }
    return out;
}

bool PartsShop::area_offered(PaintArea area) const {
    switch (area) {
        case PaintArea::Engine:
            return career_.finished() || career_.upgrade_offered(kEnginePath, 1);
        case PaintArea::Calipers:
            return career_.finished() || career_.upgrade_offered(kBrakePath, 1);
        case PaintArea::Muffler:
            return career_.part_offered(kExhaustRow, 2);  // 0x50c309: not with the tips of level 1
        default:
            return true;
    }
}

// 0x50c5f0: die Teile der Slots 11, 15, 17 müssen über Serie sein; Motor und Bremse hängen am Leistungstuning, das
// nur das Karriereauto hat.
bool PartsShop::area_paintable(PaintArea area) const {
    switch (area) {
        case PaintArea::Body:
            return true;
        case PaintArea::Rims:
            return part_choice(installed(), uint8_t(CarSlot::Wheel)) != 0;
        case PaintArea::Spoiler:
            return part_choice(installed(), uint8_t(CarSlot::Spoiler)) != 0;
        case PaintArea::Muffler:
            return part_choice(installed(), uint8_t(CarSlot::Exhaust)) != 0;
        case PaintArea::Engine:
            return fitted_level(kEnginePath) > 0;
        case PaintArea::Calipers:
            return fitted_level(kBrakePath) > 0;
    }
    return false;
}

int PartsShop::fitted_level(int path) const {
    if (career_mode_) return career_.levels()[size_t(path)];
    const auto it = career_.garage().ride_levels.find(car_.name);
    return it == career_.garage().ride_levels.end() ? 0 : it->second[size_t(path)];
}

std::vector<uint32_t> PartsShop::paint_groups(PaintArea area) const {
    switch (area) {
        case PaintArea::Rims:
            return {string_hash("RIM")};
        case PaintArea::Engine:
            return {string_hash("HOSE")};  // die Teile heißen HOSES_L1_COLOR01.., die Marke HOSE
        case PaintArea::Calipers:
            return {string_hash("CALIPER")};
        case PaintArea::Muffler:
            return {string_hash("MUFFLER")};
        default:
            break;
    }
    std::vector<uint32_t> out{paint_finish(0)};
    // METALLIC gibt es ab Stufe 2, PEARL ab Stufe 3 (0x4d7b70).
    for (int level = 2; level <= 3; ++level)
        if (colour_level_open(level)) out.push_back(paint_finish(level - 1));
    return out;
}

std::vector<ShopItem> PartsShop::items(PartCategory category, uint32_t brand) const {
    if (category == PartCategory::Paint) return colours(brand, uint8_t(CarSlot::BasePaint));
    const uint8_t slot = category_slot(category);
    const uint32_t car_hash = car_.hash();
    std::vector<ShopItem> own, shared;
    for (const CarPart& p : db_.parts()) {
        if (p.slot != slot) continue;
        const bool mine = p.car_hash == car_hash;
        bool take = false;
        switch (category) {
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
        // Stufe 4 sind die Einzelstücke aus den Samantha-Preisen (game/reward_parts.h); nur besessene werden gezeigt.
        const bool owned = career_.garage().owned.count(Garage::owned_key(slot, p.part_hash)) != 0;
        if (p.level >= 4 && !owned) continue;
        if (!spoiler_fits(car_, p)) continue;
        // CUSTOMIZE RIDE: Teile über Stufe 1 nur mit Besitz oder nach dem Finale (0x507540, Zweig [0x745e40] == 2).
        if (!career_mode_ && p.level > 1 && !owned && !career_.finished() && !career_.cheats().visual_level(p.level))
            continue;
        (mine ? own : shared).push_back(item(p));
    }
    own.insert(own.end(), shared.begin(), shared.end());
    // There is no stock wide body: the first entry is the stock body, it takes the wide one off (0x5076a9).
    if (const CarPart* body = category == PartCategory::WideBody && wide_body_installed()
                                  ? db_.stock_part(car_hash, CarSlot::Body)
                                  : nullptr) {
        ShopItem off;
        off.part = body;
        off.slot = slot;
        own.insert(own.begin(), off);
    }
    return own;
}

bool PartsShop::wide_body_owned() const {
    return std::any_of(db_.parts().begin(), db_.parts().end(), [&](const CarPart& p) {
        return p.slot == uint8_t(CarSlot::WideBody) && p.car_hash == car_.hash() &&
               career_.garage().owned.count(Garage::owned_key(p.slot, p.part_hash)) != 0;
    });
}

bool PartsShop::wide_body_installed() const {
    return part_choice(installed(), uint8_t(CarSlot::WideBody)) != 0;
}

const CarPartChoices& PartsShop::installed() const {
    return const_cast<PartsShop*>(this)->choices();
}

CarPartChoices& PartsShop::choices() {
    return career_mode_ ? career_.garage().career : career_.garage().rides[car_.name];
}

bool PartsShop::is_installed(const ShopItem& item) const {
    return item.part && part_choice(installed(), item.slot) == item.choice;
}

CarPartChoices PartsShop::preview(const ShopItem& item) const {
    CarPartChoices out = installed();
    if (item.part && !item.locked && !item.buy_level) set_part_choice(out, item.slot, item.choice);
    // Gesperrte Karosserieteile zeigt die Liste trotzdem am Auto.
    if (item.part && item.locked && item.part->slot != uint8_t(CarSlot::BasePaint))
        set_part_choice(out, item.slot, item.choice);
    return out;
}

Purchase PartsShop::install(const ShopItem& item) {
    if (!item.part || item.locked || item.buy_level) return Purchase::Locked;
    Purchase result = Purchase::Installed;
    if (item.price > 0) {
        if (!career_.spend(item.price)) return Purchase::NoMoney;
        result = Purchase::Bought;
    }
    if (career_mode_ && item.choice && result == Purchase::Bought) {
        career_.garage().owned.insert(Garage::owned_key(item.slot, item.choice));
        if (item.part->brand_hash) career_.garage().brands.insert(item.part->brand_hash);  // 0x50e3c8, 0x50f808
    }
    set_part_choice(choices(), item.slot, item.choice);
    // "Installing a custom hood will remove all hood decals."
    if (item.slot == uint8_t(CarSlot::Hood) && item.choice) clear_hood_decals(choices());
    return result;
}

}  // namespace nfsu
