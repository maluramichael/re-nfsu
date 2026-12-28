// Rufsterne (game/car_reputation, Tabelle 0x6ee3d8): Rechnung, Faktor der Style-Punkte, Sperre der Turniere, Anzeige
// im Briefing und in der Garage.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/front_end.h"
#include "frontend/front_end_flow.h"
#include "game/car_reputation.h"
#include "game/career.h"
#include "game/parts_shop.h"
#include "game/style_points.h"
#include "gfx/device.h"
#include "platform/window.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

struct Data {
    std::shared_ptr<const CarPartDatabase> parts;
    std::vector<CarTypeInfo> cars;
    std::vector<CareerEvent> events;
    std::vector<UpgradePrice> prices;

    const CarTypeInfo& miata() const { return cars.at(2); }
};

Data load(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    return Data{std::make_shared<CarPartDatabase>(CarPartDatabase::load(globalb)), load_car_types(globalb),
                load_career_events(frontb), load_upgrade_prices(frontb)};
}

const PartCategory kBought[] = {
    PartCategory::FrontBumper, PartCategory::RearBumper, PartCategory::Skirt,      PartCategory::Spoiler,
    PartCategory::Hood,        PartCategory::Roof,       PartCategory::Neon,       PartCategory::Headlight,
    PartCategory::Brakelight,  PartCategory::MufflerTip, PartCategory::WindowTint,
};

// Das beste freie, bezahlbare Teil der Liste einbauen.
void install_best(PartsShop& shop, const std::vector<ShopItem>& items) {
    const ShopItem* best = nullptr;
    for (const ShopItem& i : items)
        if (!i.locked && float(i.price) <= shop.career().cash() && i.choice && (!best || i.level > best->level))
            best = &i;
    if (!best) return;
    ShopItem item = *best;
    if (item.buy_level) shop.buy_colour_level(item.level), item.buy_level = false;
    shop.install(item);
}

// Kategorie um Kategorie einbauen, bis das Auto die Sterne hat: Anbauteile, dann Lack und Felgen.
bool buy_stars(const Data& d, Career& c, float wanted) {
    PartsShop shop(*d.parts, d.miata(), c, true);
    for (const PartCategory category : kBought) {
        if (c.car_stars() >= wanted) return true;
        install_best(shop, shop.items(category));
    }
    if (c.car_stars() >= wanted) return true;
    install_best(shop, shop.items(PartCategory::Paint, paint_finish(0)));
    if (c.car_stars() >= wanted) return true;
    std::vector<ShopItem> rims;
    for (const CarPart* brand : shop.rim_brands())
        for (const ShopItem& i : shop.items(PartCategory::Rims, brand->brand_hash)) rims.push_back(i);
    install_best(shop, rims);
    return c.car_stars() >= wanted;
}

// Erstes Teil im Slot mit der Stufe, eigene Teile des Autos vor den geteilten.
uint32_t part_of(const Data& d, uint8_t slot, int level) {
    for (const CarPart* p : d.parts->parts_for(d.miata().hash(), CarSlot(slot)))
        if (p->level == level) return p->part_hash;
    for (const CarPart& p : d.parts->parts())
        if (p.slot == slot && p.level == level) return p.part_hash;
    return 0;
}

}  // namespace

NFSU_TEST(reputation_formula) {
    const auto stars = [](int score) { return reputation_stars({score, 310, 720, 1200}); };
    check(stars(0) == 0 && stars(155) == 1 && stars(310) == 2 && stars(515) == 3 && stars(720) == 4,
          "Sterne 0, 1, 2, 3, 4 bei 0, 155, 310, 515, 720 Punkten");
    check(std::fabs(stars(960) - 4.5f) < 1e-5f && stars(1200) == 5 && stars(5000) == 5, "höchstens 5 Sterne");
    check(stars(309) < 2 && stars(719) < 4, "knapp darunter zählt nicht");
    check(reputation_stars({100, 0, 0, 0}) == 0, "ohne Preisliste keine Sterne");
}

NFSU_TEST_DATA(reputation_from_game_data) {
    const Data d = load(game_dir);
    CarPartChoices choices;
    const ReputationPoints stock = reputation_points(*d.parts, d.prices, choices);
    // The gloss paint of the factory is a part of level 1 and gives 30 points (0x4acc5b).
    check(stock.score == 30 && stock.a == 310 && stock.b == 720 && stock.c == 1200,
          "stock car 30 points, sums A " + std::to_string(stock.a) + ", B " + std::to_string(stock.b) + ", C " +
              std::to_string(stock.c));
    // Frontstoßstange Stufe 1 (50), Heckstoßstange Stufe 3 (150).
    set_part_choice(choices, 1, part_of(d, 1, 1));
    set_part_choice(choices, 2, part_of(d, 2, 3));
    const ReputationPoints two = reputation_points(*d.parts, d.prices, choices);
    check(two.score == 230 && std::fabs(car_reputation(*d.parts, d.prices, choices) - 460.0f / 310.0f) < 1e-5f,
          "two bumpers: " + std::to_string(two.score) + " points");
    check(style_award(1000, car_reputation(*d.parts, d.prices, choices)) == 1000, "1.48 stars: factor 1");
    set_part_choice(choices, 11, part_of(d, 11, 3));
    set_part_choice(choices, 8, part_of(d, 8, 3));
    const float more = car_reputation(*d.parts, d.prices, choices);
    check(style_award(1000, more) == 2000, "mit Spoiler und Haube " + std::to_string(more) + " Sterne: Faktor 2");
}

// Optikstufen der Magazine TASK_5..8 mit echten Teilen: je Slot ein Teil der verlangten Stufe.
NFSU_TEST_DATA(visual_magazine_levels) {
    const Data d = load(game_dir);
    const auto build = [&](std::initializer_list<std::pair<int, int>> wanted, int decal_slot) {
        CarPartChoices choices;
        for (const auto& [slot, level] : wanted) {
            const uint32_t hash = part_of(d, uint8_t(slot), level);
            check(hash != 0, "Teil der Stufe " + std::to_string(level) + " im Slot " + std::to_string(slot));
            set_part_choice(choices, uint8_t(slot), hash);
        }
        if (decal_slot) set_part_choice(choices, uint8_t(decal_slot), 1);
        return choices;
    };
    const auto got = [&](const CarPartChoices& c) { return visual_magazines(*d.parts, c); };
    check(got({}) == 0, "Serienauto ohne Optikmagazin");
    const auto one = build({{1, 1}, {2, 1}, {10, 1}, {11, 1}, {8, 1}, {17, 1}, {115, 1}, {116, 1}, {31, 1}}, 67);
    check(got(one) == 1, "Stufe 1: " + std::to_string(got(one)));
    CarPartChoices no_neon = one;
    set_part_choice(no_neon, 116, 0);
    check(got(no_neon) == 0, "ohne Neon keine Stufe 1");
    const auto four = build({{1, 3},
                             {2, 3},
                             {10, 3},
                             {11, 4},
                             {8, 4},
                             {17, 4},
                             {31, 4},
                             {13, 3},
                             {14, 3},
                             {7, 3},
                             {115, 3},
                             {116, 3},
                             {15, 3},
                             {30, 3}},
                            59);
    check(got(four) == 15, "alles aus den höchsten Stufen bringt alle vier: " + std::to_string(got(four)));
}

// Turniere verlangen Sterne (Event +0x18); mit den Teilen aus der Garage kommt man bis zum Finale.
NFSU_TEST_DATA(reputation_tournament_lock) {
    const Data d = load(game_dir);
    int with_stars = 0, not_tournament = 0, highest = 0;
    for (const CareerEvent& e : d.events) {
        if (!e.required_stars) continue;
        ++with_stars;
        not_tournament += e.kind != 1;
        highest = std::max(highest, int(e.required_stars));
    }
    check(with_stars == 10 && not_tournament == 0 && highest == 4, "10 Turniere verlangen 1 bis 4 Sterne");

    Career c(d.events, d.prices);
    c.set_part_database(d.parts);
    c.new_game(d.miata().name, 1, d.miata().price);
    int star_locks = 0, races = 0;
    while (!c.finished() && races < 400) {
        uint32_t chosen = c.next_event();
        if (!chosen) {
            for (const uint32_t id : c.open_events()) {
                if (c.entry_lock(id) != EntryLock::Stars) continue;
                ++star_locks;
                if (buy_stars(d, c, float(c.event(id)->required_stars))) chosen = c.next_event();
                break;
            }
            if (!chosen) break;
        }
        c.start_event(chosen);
        c.win_event(chosen, 1);
        ++races;
    }
    check(c.finished() && star_locks > 0, "Finale nach " + std::to_string(races) + " Events, " +
                                              std::to_string(star_locks) + " mal Sterne nachgekauft, " +
                                              std::to_string(c.car_stars()) + " Sterne");

    c.reset();
    c.new_game(d.miata().name, 1, d.miata().price);
    for (uint32_t id = 1; id < 14; ++id)
        if (c.event(id)) c.start_event(id), c.win_event(id, 1);
    c.refresh_open_events();
    c.buy_unlocked_upgrades();
    check(c.entry_lock(14) == EntryLock::Stars, "Turnier 14 mit Serienauto gesperrt, auch nach reset()");
    check(buy_stars(d, c, 1.0f) && c.entry_lock(14) != EntryLock::Stars, "mit einem Stern frei");
    c.award_task_magazines();
    check(c.has_magazine(14), "erster Stern bringt das Magazin MAGAZINE_TASK_4");
}

namespace {

// Turnier id auf der Karte annehmen (MEDIUM) und den Text der Meldung lesen, "" ohne Meldung.
std::string briefing_notice(const Data& d, const std::string& game_dir, uint32_t event) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career c(d.events, d.prices);
    c.new_game(d.miata().name, 1, d.miata().price);
    for (uint32_t id = 1; id < event; ++id)
        if (c.event(id)) c.start_event(id), c.win_event(id, 1);
    c.refresh_open_events();
    c.buy_unlocked_upgrades();
    c.award_task_magazines();
    while (c.new_magazine() >= 0) c.magazine_shown(c.new_magazine());  // Magazinbildschirme kämen sonst zuerst
    flow.set_career(&c);
    const auto press = [&](MenuKey key) {
        flow.press(key);
        flow.update(100);
    };
    flow.update(3000);
    flow.open_underground_menu();
    flow.update(500);
    for (int i = 0; i < 6 && flow.player().focus() != flow.player().package().find_object(feng_hash("MapScreen")); ++i)
        press(MenuKey::Down);
    press(MenuKey::Accept);
    for (int i = 0; i < 14 && flow.map_event() != event; ++i) press(MenuKey::Right);
    check(flow.map_event() == event, "Turnier " + std::to_string(event) + " auf der Karte");
    press(MenuKey::Accept);
    press(MenuKey::Accept);  // MEDIUM
    const PackagePlayer* dialog = flow.dialog();
    const int blurb = dialog ? dialog->package().find_object(feng_hash("message_blurb")) : -1;
    std::string text;
    if (blurb >= 0) {
        const ObjectState& s = dialog->state(size_t(blurb));
        if (const std::u16string* label = flow.language().find(s.label_hash)) text = to_utf8(*label);
        if (s.has_text && !s.text.empty()) text = to_utf8(s.text);
    }
    check(!flow.take_career_start(), "kein Rennstart");
    return text;
}

}  // namespace

// Das Briefing meldet die fehlenden Sterne, bei einem mit festem Satz, sonst mit eingesetzter Zahl.
NFSU_TEST_DATA(reputation_screens) {
    const Data d = load(game_dir);
    const std::string one = briefing_notice(d, game_dir, 14);
    check(one.find("1 reputation star to enter") != std::string::npos, "Meldung Turnier 14: " + one);
    const std::string two = briefing_notice(d, game_dir, 30);
    check(two.find("2 reputation stars to enter") != std::string::npos, "Meldung Turnier 30: " + two);
}

// Bilder für Belege: Karrieregarage mit Sternen und die Meldung im Briefing. Nur mit NFSU_FRONTEND_SHOT=<ordner>.
NFSU_TEST_DATA(reputation_screenshots) {
    const char* dir = std::getenv("NFSU_FRONTEND_SHOT");
    if (!dir || !*dir) return;
    const Data d = load(game_dir);
    Window window("nfsu reputation test", 1024, 768);
    Device device(window.handle(), window.width(), window.height());
    FrontEnd menu(device.get(), game_dir);
    Career c(d.events, d.prices);
    c.new_game(d.miata().name, 1, d.miata().price);
    for (uint32_t id = 1; id < 14; ++id)
        if (c.event(id)) c.start_event(id), c.win_event(id, 1);
    c.refresh_open_events();
    c.buy_unlocked_upgrades();
    menu.flow().set_career(&c);
    const auto run = [&](float seconds, const char* file) {
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Zeitschritte im Test
        for (float t = 0; t < seconds; t += 1.0f / 60) {
            window.pump_messages();
            menu.update(1.0f / 60);
            if (device.begin_frame(0xff000000)) {
                menu.draw(full_screen(device.width(), device.height()));
                device.end_frame();
            }
        }
        if (file) check(device.save_screenshot(path_join(dir, file)), std::string("Bild ") + file);
    };
    const auto press = [&](MenuKey key) {
        menu.press(key);
        run(0.3f, nullptr);
    };
    const auto focus = [&](const char* name) {
        const int wanted = menu.flow().player().package().find_object(feng_hash(name));
        for (int i = 0; i < 6 && menu.flow().player().focus() != wanted; ++i) press(MenuKey::Down);
    };
    run(1, nullptr);
    menu.flow().open_underground_menu();
    run(1, nullptr);
    focus("MapScreen");
    press(MenuKey::Accept);
    for (int i = 0; i < 14 && menu.flow().map_event() != 14; ++i) press(MenuKey::Right);
    press(MenuKey::Accept);
    press(MenuKey::Accept);
    run(1, "reputation_briefing.bmp");
    press(MenuKey::Accept);
    press(MenuKey::Back);
    press(MenuKey::Back);
    run(1, nullptr);
    c.set_part_database(menu.flow().garage().part_database());
    buy_stars(d, c, 2.5f);
    focus("CUSTOMIZE");
    press(MenuKey::Accept);
    run(2, "reputation_garage.bmp");
}
