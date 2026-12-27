// Trading the career car (game/car_trade.h, frontend/garage_trade_screens.cpp): price, parts, saving, screens.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "frontend/performance_bars.h"
#include "game/car_reputation.h"
#include "game/car_trade.h"
#include "game/parts_shop.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

std::string fmt(const char* f, double a, double b = 0) {
    char text[160];
    std::snprintf(text, sizeof(text), f, a, b);
    return text;
}

struct Data {
    explicit Data(const std::string& game_dir)
        : globalb(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"))),
          frontb(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))),
          parts(std::make_shared<CarPartDatabase>(CarPartDatabase::load(globalb))),
          cars(load_car_types(globalb)),
          ratings(CarRatings::load(globalb)),
          career(load_career_events(frontb), load_upgrade_prices(frontb)) {
        career.set_part_database(parts);
    }
    const CarTypeInfo& car(const std::string& name) const {
        for (const CarTypeInfo& c : cars)
            if (c.name == name) return c;
        throw std::runtime_error("no car " + name);
    }
    const CarPart* part(const std::string& car, int slot, int level, int sub) const {
        for (const CarPart& p : parts->parts())
            if (p.car_hash == string_hash(car) && p.slot == slot && p.level == level && p.sub == sub) return &p;
        return nullptr;
    }

    ChunkFile globalb, frontb;
    std::shared_ptr<CarPartDatabase> parts;
    std::vector<CarTypeInfo> cars;
    CarRatings ratings;
    Career career;
};

const TradeOffer* find_offer(const std::vector<TradeOffer>& offers, const std::string& car) {
    for (const TradeOffer& o : offers)
        if (o.car.name == car) return &o;
    return nullptr;
}

const CarPart* part_of(const CarPartDatabase& db, const std::string& car, int slot, uint32_t hash) {
    for (const CarPart& p : db.parts())
        if (p.car_hash == string_hash(car) && p.slot == slot && p.part_hash == hash) return &p;
    return nullptr;
}

void press(FrontEndFlow& flow, std::initializer_list<MenuKey> keys) {
    for (const MenuKey k : keys) {
        flow.press(k);
        flow.update(16);
    }
}

std::u16string text(const PackagePlayer& p, const char* name) {
    const int o = find_named(p, name);
    return o >= 0 && p.state(size_t(o)).has_text ? p.state(size_t(o)).text : std::u16string();
}

// Bright fields of the three bars on MU_PerformanceStats.fng.
std::array<int, 3> lit_fields(const PackagePlayer& page) {
    std::array<int, 3> lit{};
    for (size_t bar = 0; bar < lit.size(); ++bar)
        for (int i = 1; i <= kBarFields; ++i) {
            const int o = find_named(page, "Bar" + std::to_string(bar + 1) + "_Top_b" + std::to_string(i));
            if (o >= 0 && page.state(size_t(o)).visible) ++lit[bar];
        }
    return lit;
}

std::array<int, 3> expected_fields(const CarPerformance& p) {
    return {bar_fields(p.acceleration).bright, bar_fields(p.top_speed).bright, bar_fields(p.handling).bright};
}

bool is_page(const FrontEndFlow& flow, const char* name) {
    return flow.screen() == Screen::Garage && flow.player().package().name.find(name) != std::string::npos;
}

// On the page of the old car: forward to the new one, back and forward again, with the bars of each.
void compare_trade_bars(FrontEndFlow& flow, const Data& d, const std::string& wanted) {
    UpgradeSpec parts;
    parts.level = d.career.levels();
    const std::array<int, 3> old_bars = lit_fields(flow.player());
    check(old_bars == expected_fields(d.ratings.performance(d.career.car(), parts)), "bars of the old car");
    press(flow, {MenuKey::Accept});
    const std::array<int, 3> new_bars = lit_fields(flow.player());
    check(new_bars == expected_fields(d.ratings.performance(wanted, parts)), "bars of the new car");
    check(old_bars != new_bars, "the two cars have different bars");
    press(flow, {MenuKey::Back});
    check(lit_fields(flow.player()) == old_bars, "back shows the bars of the old car again");
    press(flow, {MenuKey::Accept});
}

// Every aftermarket body part of one car on another one: how many were looked at, how many got another level or number.
std::pair<int, int> compare_body_parts(const Data& d, const CarTypeInfo& from, const CarTypeInfo& to) {
    int checked = 0, wrong = 0;
    for (const int slot : {1, 2, 7, 8, 10, 13, 14})
        for (const CarPart& p : d.parts->parts()) {
            if (p.car_hash != from.hash() || p.slot != slot || p.level == 0) continue;
            const CarPartChoices out = carry_over_parts(*d.parts, from, to, {{uint8_t(slot), p.part_hash}});
            const CarPart* now = part_of(*d.parts, to.name, slot, part_choice(out, uint8_t(slot)));
            ++checked;
            if (!now || now->level != p.level || now->sub != p.sub) ++wrong;
        }
    return {checked, wrong};
}

// The first part for sale of three kinds, for the career car.
void buy_body_parts(Data& d) {
    PartsShop shop(*d.parts, d.car(d.career.car()), d.career, true);
    for (const PartCategory category : {PartCategory::FrontBumper, PartCategory::Skirt, PartCategory::Spoiler}) {
        const std::vector<ShopItem> items = shop.items(category);
        const auto it =
            std::find_if(items.begin(), items.end(), [](const ShopItem& i) { return i.price > 0 && !i.locked; });
        check(it != items.end() && shop.install(*it) == Purchase::Bought, "bought a part");
    }
}

}  // namespace

NFSU_TEST(car_trade_cost) {
    check(trade_cost(2.0f, 3.0f) == 3500, "one point faster costs 3500");
    check(trade_cost(3.0f, 2.0f) == -3500, "one point slower pays 3500 out");
    check(trade_cost(2.0f, 2.0f) == 0 && trade_cost(0.0f, 0.0001f) == 0, "the amount is cut to whole numbers");
}

NFSU_TEST_DATA(car_trade_parts) {
    const Data d(game_dir);
    const CarTypeInfo &miata = d.car("MIATA"), &golf = d.car("GOLF"), &civic = d.car("CIVIC");
    const auto [checked, wrong] = compare_body_parts(d, miata, civic);
    check(checked > 40 && wrong == 0, fmt("%.0f body parts keep level and number, %.0f wrong", checked, wrong));

    const CarPart* spoiler = d.part("MIATA", 11, 2, 3);
    if (!spoiler) return check(false, "MIATA has spoiler level 2 number 3");
    const CarPartChoices wing{{uint8_t(CarSlot::Spoiler), spoiler->part_hash}};
    const CarPart* on_civic =
        part_of(*d.parts, "CIVIC", 11, part_choice(carry_over_parts(*d.parts, miata, civic, wing), 11));
    const CarPart* on_golf =
        part_of(*d.parts, "GOLF", 11, part_choice(carry_over_parts(*d.parts, miata, golf, wing), 11));
    check(on_civic && on_civic->level == 2 && on_civic->sub == 3, "spoiler: same number on another saloon");
    check(on_golf && on_golf->level == 2 && on_golf->sub == 1, "spoiler: number 1 of the level on a hatchback");

    // Paint, rims, tint, decals and vinyls.
    const CarPart* small = nullptr;
    for (const CarPart* p : d.parts->parts_for(miata.hash(), CarSlot(24)))
        if (p->name.find("SMALL") != std::string::npos) small = p;
    if (!small) return check(false, "MIATA has the small layout on the left panel");
    const CarPartChoices shared{{uint8_t(17), 0x1234U}, {uint8_t(24), small->part_hash}, {uint8_t(30), 0x2345U},
                                {uint8_t(41), 0x3456U}, {uint8_t(99), 0x4567U},          {uint8_t(115), 0x5678U}};
    const CarPartChoices moved = carry_over_parts(*d.parts, miata, civic, shared);
    bool kept = true;
    for (const int slot : {17, 30, 41, 99, 115})
        kept = kept && part_choice(moved, uint8_t(slot)) == part_choice(shared, uint8_t(slot));
    check(kept, "parts that fit every car stay as they are");
    const CarPart* area = part_of(*d.parts, "CIVIC", 24, part_choice(moved, 24));
    check(area && area->name == small->name, "decal area keeps its layout");
    auto body_vinyl = [&](const std::string& car, int n) {
        for (const CarPart& p : d.parts->parts())
            if (p.slot == 31 && p.part_hash == string_hash(car + "_BODY_" + std::to_string(n)))
                return p.attribute_or(car_attr::TextureName, 0);
        return 0u;
    };
    const uint32_t from = body_vinyl("MIATA", 2), to = body_vinyl("CIVIC", 2);
    const CarPartChoices vinyls =
        carry_over_parts(*d.parts, miata, civic, {{uint8_t(31), 0x6789U}, {uint8_t(33), from}});
    check(from && to && part_choice(vinyls, 33) == to, "body vinyl 2 becomes body vinyl 2 of the new car");
    check(part_choice(vinyls, 31) == 0x6789, "other vinyls stay");
}

// The unique parts of the reward screens (docs/frontend/reward-screens.md) and a trade.
NFSU_TEST_DATA(car_trade_keeps_unique_parts) {
    Data d(game_dir);
    Career& c = d.career;
    c.new_game("MIATA", 1, d.car("MIATA").price);
    for (uint32_t id = 1; id <= 20; ++id) c.win_event(id, 1);
    c.take_junkman(0);
    const CarPart* wide = nullptr;
    for (const CarPart& p : d.parts->parts())
        if (!wide && p.slot == uint8_t(CarSlot::WideBody) && p.car_hash == d.car("MIATA").hash() && p.level == 4)
            wide = &p;
    if (!wide) return check(false, "the MIATA has a wide body");
    set_part_choice(c.garage().career, int(CarSlot::WideBody), wide->part_hash);
    c.garage().owned.insert(Garage::owned_key(wide->slot, wide->part_hash));

    const std::vector<TradeOffer> offers = trade_offers(c, *d.parts, d.cars, d.ratings);
    const TradeOffer* offer = find_offer(offers, "CIVIC");
    if (!offer) return check(false, "CIVIC is offered");
    const float want =
        (d.ratings.rating("CIVIC", c.levels(), c.junkman()) - d.ratings.rating("MIATA", c.levels(), c.junkman())) *
        3500;
    check(d.ratings.rating("CIVIC", c.levels(), c.junkman()) > d.ratings.rating("CIVIC", c.levels()),
          "a Junkman part raises the performance value");
    check(std::fabs(float(offer->cost) - want) <= 1, fmt("CIVIC costs %.0f, Junkman part included", offer->cost));
    const std::array<bool, 11> junkman = c.junkman();
    check(trade_career_car(c, *d.parts, d.cars, *offer), "trade goes through");
    check(c.junkman() == junkman && c.junkman()[0], "the Junkman part stays");
    const PartsShop shop(*d.parts, d.car("CIVIC"), c, true);
    check(shop.wide_body_owned() && shop.wide_body_installed(), "the new car has a wide body of its own, owned");
}

NFSU_TEST_DATA(car_trade_save_and_reload) {
    Data d(game_dir);
    Career& c = d.career;
    c.new_game("MIATA", 1, d.car("MIATA").price);
    for (uint32_t id = 1; id <= 20; ++id) c.win_event(id, 1);
    c.buy_unlocked_upgrades();
    buy_body_parts(d);
    const std::vector<TradeOffer> offers = trade_offers(c, *d.parts, d.cars, d.ratings);
    std::string list;
    for (const TradeOffer& o : offers) list += o.car.name + "=" + std::to_string(o.cost) + " ";
    check(offers.size() >= 5 && !find_offer(offers, "MIATA"), "offered: " + list);
    bool all_free = true;
    for (const TradeOffer& o : offers) all_free = all_free && o.car.usage == 0 && c.car_unlocked(o.car.hash());
    check(all_free, "only unlocked tuner cars are offered");

    const TradeOffer* offer = find_offer(offers, "CIVIC");
    if (!offer) return check(false, "CIVIC is offered");
    const float want = (d.ratings.rating("CIVIC", c.levels()) - d.ratings.rating("MIATA", c.levels())) * 3500;
    check(std::fabs(float(offer->cost) - want) <= 1, fmt("CIVIC costs %.0f", offer->cost));
    const float cash = c.cash(), spent = c.spent(), stars = c.car_stars();
    const std::array<int, 11> levels = c.levels();
    const CarPartChoices old_parts = c.garage().career;
    check(trade_career_car(c, *d.parts, d.cars, *offer), "trade goes through");
    check(c.car() == "CIVIC" && c.cash() == cash - float(offer->cost) && c.spent() == spent + float(offer->cost),
          fmt("cash %.0f after %.0f", c.cash(), cash));
    check(c.levels() == levels && c.garage().career.size() == old_parts.size() && c.car_stars() == stars,
          fmt("performance parts, body parts and %.2f stars stay", stars));
    const PartsShop shop(*d.parts, d.car("CIVIC"), c, true);
    int installed = 0;
    for (const PartCategory category : {PartCategory::FrontBumper, PartCategory::Skirt, PartCategory::Spoiler})
        for (const ShopItem& i : shop.items(category))
            if (i.choice && shop.is_installed(i)) installed += i.price == 0 ? 1 : 0;
    check(installed == 3, "the parts are on the new car and count as bought");

    Career loaded(c.events(), c.prices());
    loaded.set_part_database(d.parts);
    check(loaded.load(c.save()), "saved game loads");
    check(loaded.car() == "CIVIC" && loaded.cash() == c.cash() && loaded.levels() == levels &&
              loaded.garage().career == c.garage().career && loaded.garage().owned == c.garage().owned &&
              loaded.car_stars() == stars,
          "car, cash, parts and stars are right after loading");

    // Back to the first car: same price the other way, the old parts again.
    const std::vector<TradeOffer> back = trade_offers(loaded, *d.parts, d.cars, d.ratings);
    const TradeOffer* miata = find_offer(back, "MIATA");
    check(miata && miata->cost == -offer->cost && miata->parts == old_parts, "trading back undoes the trade");
}

NFSU_TEST_DATA(garage_trade_screens) {
    Data d(game_dir);
    Career& c = d.career;
    c.new_game("GOLF", 1, d.car("GOLF").price);  // slow, so that other cars cost money
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.set_skip_prolog(true);
    flow.update(3000);
    press(flow, {MenuKey::Up, MenuKey::Accept});
    const int customize = find_named(flow.player(), "CUSTOMIZE");
    for (int i = 0; i < 6 && flow.player().focus() != customize; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept, MenuKey::Right, MenuKey::Right});
    check(is_page(flow, "MU_Garage.fng") && text(flow.player(), "GarageCategoryHeading") == u"Trade In",
          "third entry of the garage is Trade In");
    press(flow, {MenuKey::Accept});
    check(is_page(flow, "MU_UG_TradeCareerCar.fng"), "Trade In opens the list of cars");
    const TradeOffer* o = flow.garage().offer();
    if (!o) return check(false, "a car is highlighted");
    check(flow.shown_car() == o->car.name && o->car.name != c.car(), "the new car stands in the garage");

    press(flow, {MenuKey::Left});
    check(flow.garage().offer() == o, "the list stops at its first car");
    const std::vector<TradeOffer> offers = trade_offers(c, *d.parts, d.cars, d.ratings);
    // The most expensive car, without the cash for it.
    size_t dear = 0;
    for (size_t i = 0; i < offers.size(); ++i)
        if (offers[i].cost > offers[dear].cost) dear = i;
    for (size_t i = 0; i < dear; ++i) press(flow, {MenuKey::Right});
    o = flow.garage().offer();
    check(o && o->car.name == offers[dear].car.name && o->cost > 0, fmt("dearest car costs %.0f", offers[dear].cost));
    if (!o) return;
    check(text(flow.player(), "TradeInCost") == u"Trade In Cost: " + widen(std::to_string(o->cost)), "price line");
    c.spend(int(c.cash()));
    press(flow, {MenuKey::Accept});
    check(flow.dialog() && is_page(flow, "MU_UG_TradeCareerCar.fng"), "too expensive: message, no trade");
    press(flow, {MenuKey::Accept});

    c.win_event(1, 1);
    while (c.cash() < float(offers[dear].cost)) c.win_event(1, 1);
    const std::string old = c.car(), wanted = offers[dear].car.name;
    const float cash = c.cash();
    press(flow, {MenuKey::Accept});
    check(is_page(flow, "MU_PerformanceStats.fng"), "performance of the old car");
    compare_trade_bars(flow, d, wanted);
    check(is_page(flow, "MU_PerformanceStats.fng"), "performance of the new car, back leads to the old one");
    press(flow, {MenuKey::Accept});
    check(is_page(flow, "MU_UG_TradeCarConfirm.fng"), "question before the trade");
    press(flow, {MenuKey::Accept});
    check(is_page(flow, "MU_UG_TradeCareerCar.fng") && c.car() == old && c.cash() == cash, "Cancel trades nothing");
    flow.take_save_request();
    press(flow, {MenuKey::Accept, MenuKey::Accept, MenuKey::Accept, MenuKey::Left, MenuKey::Accept});
    check(is_page(flow, "MU_Garage.fng") && c.car() == wanted && c.cash() == cash - float(offers[dear].cost),
          "OK trades the car and leads back to the garage");
    check(flow.take_save_request() && flow.shown_car() == wanted && flow.garage().car() == wanted,
          "the trade is saved and the garage works on the new car");
    press(flow, {MenuKey::Back});
    check(flow.screen() == Screen::UgMenu && flow.shown_car() == wanted, "underground menu shows the new car");
}
