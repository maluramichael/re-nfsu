// Optisches Tuning ohne Grafik: Angebot, Preise, Sperren, Kauf (game/parts_shop.h) und Spielstand
// (game/car_customization.h). Werte aus FrontEnd/FrontB.lzc und Global/GLOBALB.BUN.
#include <algorithm>
#include <set>
#include <string>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "game/career.h"
#include "game/parts_shop.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

struct Data {
    CarPartDatabase parts;
    std::vector<CarTypeInfo> cars;
    Career career;

    const CarTypeInfo& car(const std::string& name) const {
        return *std::find_if(cars.begin(), cars.end(), [&](const CarTypeInfo& c) { return c.name == name; });
    }
};

Data load(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    return Data{CarPartDatabase::load(globalb), load_car_types(globalb),
                Career(load_career_events(frontb), load_upgrade_prices(frontb))};
}

const ShopItem* named(const std::vector<ShopItem>& items, const std::string& name) {
    for (const ShopItem& i : items)
        if (i.part->name == name) return &i;
    return nullptr;
}

}  // namespace

NFSU_TEST(parts_shop_save_lines) {
    Career a({});
    a.garage().rides["MIATA"] = {{uint8_t(1), 0x11223344u}, {uint8_t(30), 0xaabbccddu}};
    Career b({});
    check(b.load(a.save()) && !b.active() && b.car().empty() && b.garage().rides["MIATA"].size() == 2,
          "ohne Karriere bleiben die Autos aus CUSTOMIZE RIDE erhalten");
    a.new_game("MIATA", 1, 0);
    a.garage().career = {{uint8_t(115), 1u}, {uint8_t(116), 2u}};
    a.garage().owned.insert(Garage::owned_key(115, 0x1));
    Career c({});
    check(c.load(a.save()) && c.active() && c.garage().career == a.garage().career &&
              c.garage().owned == a.garage().owned && c.garage().rides == a.garage().rides,
          "Teile, Gekauftes und Schnellrennautos überstehen Speichern und Laden");
    Career d({});
    d.new_game("MIATA", 1, 0);
    check(d.save().find("parts") == std::string::npos && d.save().find("ride") == std::string::npos &&
              c.load(d.save()) && c.garage().empty(),
          "Stand ohne Optikzeilen lädt als Serienauto");
}

NFSU_TEST_DATA(parts_shop_career) {
    Data d = load(game_dir);
    Career& c = d.career;
    c.new_game("MIATA", 1, 9500);
    c.win_event(1, 1);
    const float cash = c.cash();
    PartsShop shop(d.parts, d.car("MIATA"), c, true);

    const std::vector<ShopItem> front = shop.items(PartCategory::FrontBumper);
    check(front.size() == 16 && front[0].level == 0 && front[0].choice == 0 && front[0].price == 0,
          "MIATA: 16 Frontstoßstangen, die erste ist Serie");
    const ShopItem* l1 = named(front, "SNYPER");
    const ShopItem* l2 = named(front, "RENEGADE");
    check(l1 && !l1->locked && l1->price == 500 && l2 && l2->locked && l2->price == 1000,
          "Stufe 1 frei für 500, Stufe 2 gesperrt (Preisliste 0x34a01 Zeile 9)");
    if (!l1 || !l2) return;
    check(shop.install(*l2) == Purchase::Locked && c.cash() == cash, "gesperrtes Teil kostet nichts");

    const CarPartChoices before = shop.installed();
    check(part_choice(shop.preview(*l1), 1) == l1->choice && shop.installed() == before, "Vorschau ändert nichts");
    check(shop.install(*l1) == Purchase::Bought && c.cash() == cash - 500 &&
              part_choice(c.garage().career, 1) == l1->choice,
          "gekauft und eingebaut");
    check(shop.install(front[0]) == Purchase::Installed && part_choice(c.garage().career, 1) == 0, "zurück auf Serie");
    const std::vector<ShopItem> again = shop.items(PartCategory::FrontBumper);
    const ShopItem* owned = named(again, "SNYPER");
    check(owned && owned->price == 0 && shop.install(*owned) == Purchase::Installed && c.cash() == cash - 500,
          "gekaufte Teile kosten nichts mehr");

    // Belohnung {0, 9, 2}: Event 44 gibt Frontstoßstangen Stufe 2 frei.
    c.win_event(44, 1);
    const std::vector<ShopItem> later = shop.items(PartCategory::FrontBumper);
    const ShopItem* open = named(later, "RENEGADE");
    check(open && !open->locked, "nach Event 44 ist Stufe 2 frei");

    Career poor = load(game_dir).career;
    poor.new_game("MIATA", 1, 10000);
    PartsShop broke(d.parts, d.car("MIATA"), poor, true);
    const std::vector<ShopItem> offer = broke.items(PartCategory::FrontBumper);
    check(broke.install(*named(offer, "SNYPER")) == Purchase::NoMoney && poor.garage().career.empty(),
          "ohne Geld wird nichts eingebaut");
}

NFSU_TEST_DATA(parts_shop_categories) {
    Data d = load(game_dir);
    d.career.new_game("MIATA", 1, 9500);
    PartsShop shop(d.parts, d.car("MIATA"), d.career, true);
    check(shop.items(PartCategory::RearBumper).size() == 16 && shop.items(PartCategory::Skirt).size() == 16 &&
              shop.items(PartCategory::Spoiler).size() == 18 && shop.items(PartCategory::Hood).size() == 18 &&
              shop.items(PartCategory::Roof).size() == 10,
          "Karosserie: Stufe 4 wird nicht angeboten");
    check(shop.items(PartCategory::Headlight).size() == 5 && shop.items(PartCategory::Brakelight).size() == 5 &&
              shop.items(PartCategory::MufflerTip).size() == 11,
          "Leuchten und Endrohre");
    const std::vector<ShopItem> tint = shop.items(PartCategory::WindowTint);
    const std::vector<ShopItem> neon = shop.items(PartCategory::Neon);
    check(tint.size() == 19 && tint[0].choice == 0 && neon.size() == 25 && neon[0].choice == 0,
          "19 Tönungen, 25 mal Neon, je mit dem Eintrag ohne");
    check(shop.items(PartCategory::Paint, paint_finish(0)).size() == 60 &&
              shop.items(PartCategory::Paint, paint_finish(1)).size() == 30 &&
              shop.items(PartCategory::Paint, paint_finish(2)).size() == 30,
          "Lack: GLOSS 60, METAL 30, PEARL 30");

    const std::vector<ShopItem> gloss = shop.items(PartCategory::Paint, paint_finish(0));
    int stock = 0;
    for (const ShopItem& i : gloss)
        if (i.choice == 0) stock += shop.is_installed(i) && i.price == 0;
    check(stock == 1, "der Vorgabelack gilt als eingebaut und kostet nichts");

    const std::vector<const CarPart*> brands = shop.rim_brands();
    check(brands.size() == 7, "sieben Felgenmarken");
    check(d.car("MIATA").rim_outer_radius == 23 && d.car("SKYLINE").rim_outer_radius == 26,
          "Reifenmaß aus CarTypeInfo");
    size_t rims = 0;
    bool fits = true;
    for (const CarPart* b : brands) {
        const std::vector<ShopItem> list = shop.items(PartCategory::Rims, b->part_hash);
        check(!list.empty() && list[0].level == 0, "jede Marke beginnt mit dem Serienrad");
        for (const ShopItem& i : list) {
            uint32_t outer = 0;
            if (i.level) fits = fits && i.part->attribute(car_attr::OuterRadius, outer) && outer == 23, ++rims;
        }
    }
    check(fits && rims > 50, "nur Felgen im Reifenmaß der MIATA (" + std::to_string(rims) + ")");

    // CUSTOMIZE RIDE: kostenlos, über Stufe 1 erst nach dem Finale, eigener Stand je Auto.
    PartsShop ride(d.parts, d.car("MIATA"), d.career, false);
    const std::vector<ShopItem> front = ride.items(PartCategory::FrontBumper);
    bool low = !front.empty();
    for (const ShopItem& i : front) low = low && i.level <= 1 && i.price == 0;
    check(low && front.size() == 3, "CUSTOMIZE RIDE: Serie und zwei Teile der Stufe 1, ohne Preis");
    const float cash = d.career.cash();
    check(ride.install(front[1]) == Purchase::Installed && d.career.cash() == cash &&
              d.career.garage().career.empty() && d.career.garage().rides["MIATA"].size() == 1 &&
              d.career.garage().owned.empty(),
          "ändert nur das Schnellrennauto");
    d.career.win_event(113, 1);
    check(ride.items(PartCategory::FrontBumper).size() == 16, "nach dem Finale alles bis Stufe 3");
}

// 0x50c309 asks for the tips of level 2 (row 2 of the price list).
NFSU_TEST_DATA(parts_shop_muffler_paint) {
    constexpr int kTipRow = 2;
    Data d = load(game_dir);
    Career& c = d.career;
    c.new_game("MIATA", 1, 9500);
    const PartsShop shop(d.parts, d.car("MIATA"), c, true);
    bool follows_level_2 = true, level_1_alone = false, offered = false;
    for (uint32_t id = 1; id <= 111; ++id) {
        if (!c.event(id)) continue;
        c.win_event(id, 1);
        offered = shop.area_offered(PaintArea::Muffler);
        follows_level_2 = follows_level_2 && offered == c.part_unlocked(kTipRow, 2);
        level_1_alone = level_1_alone || (c.part_unlocked(kTipRow, 1) && !offered);
    }
    check(follows_level_2 && offered, "the muffler can be painted once its tips of level 2 are unlocked");
    check(level_1_alone, "level 1 alone is not enough");
}
