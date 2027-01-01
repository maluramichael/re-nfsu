// Garage: Weg durch die Originalpakete ohne Grafik (frontend/garage_screens.h), Kauf mit Rückfrage und der
// Zusammenbau jedes angebotenen Teils.
#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/car_customization.h"
#include "game/career.h"
#include "game/parts_shop.h"
#include "game/profiles.h"
#include "scene/car_model.h"
#include "temp_folder.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

void press(FrontEndFlow& flow, std::initializer_list<MenuKey> keys) {
    for (const MenuKey k : keys) {
        flow.press(k);
        flow.update(16);
    }
}

// Texturen der sichtbaren Vorschaubilder ("thumb").
void collect_thumbs(const PackagePlayer& p, std::set<uint32_t>& out) {
    uint32_t thumb = feng_hash("thumb");  // ohne const: sonst meldet v141 den Überlauf der Hashrechnung (C4307)
    for (size_t i = 0; i < p.object_count(); ++i)
        if (p.package().objects[i].hash == thumb && p.state(i).visible && p.state(i).texture_hash)
            out.insert(p.state(i).texture_hash);
}

std::u16string text_of(const PackagePlayer& p, const char* name) {
    const int o = find_named(p, name);
    return o >= 0 && p.state(size_t(o)).has_text ? p.state(size_t(o)).text : std::u16string();
}

// Von "Hauptmenü" über GO UNDERGROUND und CUSTOMIZE in die Garage.
void open_career_garage(FrontEndFlow& flow) {
    flow.set_skip_prolog(true);  // Entwicklerschalter des Originals: GO UNDERGROUND ohne Prolog
    press(flow, {MenuKey::Up, MenuKey::Accept});
    const int customize = find_named(flow.player(), "CUSTOMIZE");
    for (int i = 0; i < 6 && flow.player().focus() != customize; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept});
}

}  // namespace

NFSU_TEST_DATA(garage_buy_and_install) {
    Career c = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_career_garage(flow);
    check(flow.screen() == Screen::Garage && flow.garage().car() == "MIATA", "CUSTOMIZE führt in die Garage");
    if (flow.screen() != Screen::Garage) return;
    c.win_event(1, 1);  // Preisgeld für das erste Teil
    flow.take_save_request();

    // Visual -> Body -> Front Bumper, ein Teil weiter.
    press(flow, {MenuKey::Accept, MenuKey::Accept, MenuKey::Accept, MenuKey::Right});
    const ShopItem* item = flow.garage().selected();
    check(item && item->part->name == "SNYPER" && item->price == 500, "SNYPER für 500 markiert");
    if (!item) return;
    const uint32_t snyper = item->choice;
    check(part_choice(flow.shown_parts(), 1) == snyper && c.garage().career.empty(),
          "Vorschau am 3D-Auto, noch nicht gekauft");
    check(text_of(flow.player(), "PartsPrice") == u"Price: $$500", "Preis steht im Paket");

    const float cash = c.cash();
    press(flow, {MenuKey::Accept});
    check(flow.dialog() != nullptr, "Rückfrage vor dem Kauf");
    press(flow, {MenuKey::Back});
    check(!flow.dialog() && c.cash() == cash && c.garage().career.empty(), "Nein kauft nichts");
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(c.cash() == cash - 500 && part_choice(c.garage().career, 1) == snyper, "Ja kauft und baut ein");
    check(flow.take_save_request(), "Kauf wird gespeichert");

    // Gesperrtes Teil: kein Dialog, kein Kauf.
    press(flow, {MenuKey::Right, MenuKey::Right, MenuKey::Accept});
    check(flow.garage().selected() && flow.garage().selected()->locked && !flow.dialog() && c.cash() == cash - 500,
          "gesperrtes Teil lässt sich nicht kaufen");

    // Zurück verwirft die Vorschau.
    press(flow, {MenuKey::Back});
    check(part_choice(flow.shown_parts(), 1) == snyper, "zurück zeigt wieder das eingebaute Teil");

    press(flow, {MenuKey::Back, MenuKey::Back, MenuKey::Back});
    check(flow.screen() == Screen::UgMenu && part_choice(flow.shown_parts(), 1) == snyper,
          "Knotenpunkt zeigt das umgebaute Karriereauto");

    // Leistungsteile bleiben erreichbar.
    open_career_garage(flow);
    press(flow, {MenuKey::Right, MenuKey::Accept});
    check(flow.screen() == Screen::UgShop, "Performance führt zu den Leistungsteilen");
    press(flow, {MenuKey::Back});
    check(flow.screen() == Screen::Garage, "und zurück in die Garage");
}

// The plate of GarageMain.fng names the player (0x4b09ed), the bank is there in career mode only.
NFSU_TEST_DATA(garage_name_plate) {
    const nfsu::test::TempFolder folder("garage_name_plate");
    Career c = load_career(game_dir);
    Profiles profiles(folder.path());
    profiles.create("Max", c);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.set_profiles(&profiles);
    flow.update(3000);
    auto plate = [&] { return flow.background() ? text_of(*flow.background(), "PlayerName_P1") : std::u16string(); };
    auto bank_shown = [&] {
        const int o = flow.background() ? find_named(*flow.background(), "cashola") : -1;
        return o >= 0 && flow.background()->state(size_t(o)).visible;
    };
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(flow.screen() == Screen::CarSelect && plate() == u"Max" && !bank_shown(), "car selection: player, no bank");
    press(flow, {MenuKey::Right});
    check(plate() == u"Max", "and still the player with the next car");
    press(flow, {MenuKey::Back, MenuKey::Back});
    open_career_garage(flow);
    check(flow.screen() == Screen::Garage && plate() == u"Max" && bank_shown(), "career garage: player and bank");
}

// CUSTOMIZE RIDE aus dem Hauptmenü, ohne begonnene Karriere; das Auto fährt so ins Schnellrennen.
NFSU_TEST_DATA(garage_customize_ride) {
    Career c = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    const int customize = find_named(flow.player(), "Customize");
    for (int i = 0; i < 8 && flow.player().focus() != customize; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::RideSelect, "CUSTOMIZE RIDE: Autowahl");
    if (flow.screen() != Screen::RideSelect) return;
    const std::string car = flow.shown_car();
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::Garage && !flow.garage().career_mode(), "Garage ohne Preise");
    press(flow, {MenuKey::Right});
    check(flow.garage().index() == 1, "Performance stands beside Visual");
    press(flow, {MenuKey::Left});
    // Visual -> Paint -> Base, eine Farbe weiter, einbauen.
    press(flow, {MenuKey::Accept, MenuKey::Right, MenuKey::Right, MenuKey::Right, MenuKey::Accept, MenuKey::Accept,
                 MenuKey::Right});
    const ShopItem* item = flow.garage().selected();
    check(item && item->price == 0 && !item->locked, "Lack ist kostenlos");
    if (!item) return;
    const uint32_t paint = item->choice;
    press(flow, {MenuKey::Accept});
    check(flow.dialog() != nullptr, "Rückfrage Apply this Paint?");
    press(flow, {MenuKey::Accept});
    check(!flow.dialog() && part_choice(c.garage().rides[car], 30) == paint && !c.active() && flow.take_save_request(),
          "eingebaut und gespeichert, ohne eine Karriere zu beginnen");
    // "C" wechselt die Lackart, sobald es eine zweite gibt (nach dem Finale ist alles frei).
    c.win_event(113, 1);
    press(flow, {MenuKey::Customize});
    check(text_of(flow.player(), "ColorCategoryHeader") == u"Metallic Paint", "C wechselt zu Metallic");

    press(flow, {MenuKey::Back, MenuKey::Back, MenuKey::Back, MenuKey::Back, MenuKey::Back});
    check(flow.screen() == Screen::MainMenu, "zurück ins Hauptmenü");
    // Quick race: circuit, the same car, first track, options as they are.
    const int quick = find_named(flow.player(), "QuickRace");
    for (int i = 0; i < 8 && flow.player().focus() != quick; ++i) press(flow, {MenuKey::Up});
    press(flow, {MenuKey::Accept, MenuKey::Accept, MenuKey::Accept, MenuKey::Accept, MenuKey::Accept});
    const auto race = flow.take_race_request();
    check(race && race->car == car && part_choice(race->parts, 30) == paint, "das Rennen bekommt die Teile");
}

// CUSTOMIZE RIDE, hub: Performance is there in every mode and never locked. Its page has stock and the levels bought in
// the career, after the finale all of them, and costs nothing (Speed.exe 1.4, 0x504dcb, 0x50a77e, 0x50ab00).
NFSU_TEST_DATA(garage_customize_ride_performance) {
    Career c = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    const int customize = find_named(flow.player(), "Customize");
    for (int i = 0; i < 8 && flow.player().focus() != customize; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept});
    const std::string car = flow.shown_car();
    press(flow, {MenuKey::Accept, MenuKey::Right});
    check(flow.screen() == Screen::Garage && flow.garage().index() == 1, "Performance is the second entry");
    std::set<uint32_t> shown;
    collect_thumbs(flow.player(), shown);
    check(shown.count(feng_hash("BROWSER_PERFORMANCE")) == 1, "with its picture");
    press(flow, {MenuKey::Right});
    check(flow.garage().index() == 2, "then Restore Custom Car, then Store Custom Car");
    press(flow, {MenuKey::Right});
    check(flow.garage().index() == 3, "Store Custom Car is the last entry outside the career");
    press(flow, {MenuKey::Right});
    check(flow.garage().index() == 3, "and the end of the list stops");
    press(flow, {MenuKey::Left, MenuKey::Left});

    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::Tuning && flow.shown_car() == car, "the performance page of the same car");
    if (flow.screen() != Screen::Tuning) return;
    press(flow, {MenuKey::Right});
    check(flow.levels()[kEnginePath] == 0, "nothing bought: only stock");
    press(flow, {MenuKey::Back});
    check(flow.screen() == Screen::Garage && flow.garage().index() == 1, "Back: the hub, still on Performance");

    c.win_event(113, 1);
    const float cash = c.cash();
    press(flow, {MenuKey::Accept, MenuKey::Right, MenuKey::Right, MenuKey::Right, MenuKey::Right});
    press(flow, {MenuKey::Accept, MenuKey::Accept, MenuKey::Accept});  // level, brand, question
    check(flow.levels()[kEnginePath] == 3 && c.cash() == cash, "after the finale every level, free");
    check(c.levels()[kEnginePath] == 0, "the career car stays as it is");
    press(flow, {MenuKey::Back});
    check(flow.screen() == Screen::Garage && flow.levels()[kEnginePath] == 3, "Back: the hub, the engine is fitted");
    press(flow, {MenuKey::Customize});
    check(flow.levels()[kEnginePath] == 0, "Change to stock takes the performance parts off too");
}

// A level bought in the career is open in CUSTOMIZE RIDE, the next one is not.
NFSU_TEST_DATA(garage_customize_ride_bought_levels) {
    Career c = load_career(game_dir);
    c.new_game("MIATA");
    for (uint32_t id = 1; id <= 111; ++id)  // every level unlocked and money for it, but no finale
        if (c.event(id)) c.start_event(id), c.win_event(id, 1);
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    GarageScreens garage;
    check(garage.offers_upgrade(kEnginePath, 3), "no garage open (key C in the car list): every level");
    garage.set_data(std::make_shared<CarPartDatabase>(CarPartDatabase::load(globalb)), load_car_types(globalb));
    constexpr bool kCareerMode = false;  // CUSTOMIZE RIDE
    if (!garage.open(c, "MIATA", kCareerMode)) throw std::runtime_error("no garage for the MIATA");
    check(garage.offers_upgrade(kEnginePath, 0) && !garage.offers_upgrade(kEnginePath, 1), "unlocked is not enough");
    check(c.buy_upgrade(kEnginePath, 1) == Purchase::Bought, "engine level 1 bought");
    check(garage.offers_upgrade(kEnginePath, 1) && !garage.offers_upgrade(kEnginePath, 2), "level 1 and no more");
}

// Jede Seite zeigt Symbole, die es in FrontB.lzc gibt.
NFSU_TEST_DATA(garage_icons) {
    Career c = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_career_garage(flow);
    if (flow.screen() != Screen::Garage) return;
    std::set<uint32_t> shown;
    auto walk = [&](int count) {
        for (int i = 0; i < count; ++i) {
            collect_thumbs(flow.player(), shown);
            press(flow, {MenuKey::Right});
            flow.update(600);  // the row scrolls there in half a second
        }
        for (int i = 0; i < count; ++i) press(flow, {MenuKey::Left});  // the list does not go round
    };
    walk(3);                         // Knoten
    press(flow, {MenuKey::Accept});  // Visual
    walk(6);
    press(flow, {MenuKey::Accept});  // Body
    walk(6);
    for (int k = 0; k < 6; ++k) {  // jede Teileliste der Karosserie
        press(flow, {MenuKey::Accept});
        collect_thumbs(flow.player(), shown);
        press(flow, {MenuKey::Back, MenuKey::Right});
    }
    press(flow, {MenuKey::Back, MenuKey::Right, MenuKey::Accept});  // Felgenmarken
    walk(7);
    press(flow, {MenuKey::Back, MenuKey::Right, MenuKey::Accept});  // Zubehör
    walk(5);
    for (int k = 0; k < 5; ++k) {
        press(flow, {MenuKey::Accept});
        collect_thumbs(flow.player(), shown);
        press(flow, {MenuKey::Back, MenuKey::Right});
    }
    std::set<uint32_t> textures;
    for (const TextureImage& t : load_texture_packs(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))))
        textures.insert(t.hash);
    for (const char* level : {"STOCK", "STOCK_F", "1", "2", "3", "UNIQUE", "UNIQUE_E"})
        check(textures.count(string_hash(std::string("UPGRADE_LEVEL_") + level)) == 1,
              std::string("picture of the level icon ") + level);
    int missing = 0;
    for (uint32_t h : shown) missing += textures.count(h) == 0;
    // 3 am Knoten, 6 unter Visual, 6 Karosserie, 7 Marken, 5 Zubehör.
    check(shown.size() == 27 && missing == 0, "27 verschiedene Symbole, alle vorhanden (" +
                                                  std::to_string(shown.size()) + ", fehlen " + std::to_string(missing) +
                                                  ")");
}

namespace {

bool bar_shows(const FrontEndFlow& flow, const char* name) {
    const int o = flow.middle() ? find_named(*flow.middle(), name) : -1;
    return o >= 0 && flow.middle()->state(size_t(o)).visible;
}

uint32_t level_icon(const FrontEndFlow& flow) {
    if (!bar_shows(flow, "UpgradeLevelIcon")) return 0;
    return flow.middle()->state(size_t(find_named(*flow.middle(), "UpgradeLevelIcon"))).texture_hash;
}

// First event that unlocks a level of this row of the price list.
const CareerEvent* event_unlocking(const Career& c, int row, uint32_t level) {
    for (const CareerEvent& e : c.events())
        for (const CareerReward& r : e.rewards)
            if (r.kind == 0 && r.value == uint32_t(row) && r.arg == level) return &e;
    return nullptr;
}

constexpr int kFrontBumperRow = 9;

}  // namespace

// 0x504450: the garage remembers the part it tries on, the menu then draws no glow on lamps being chosen (0x56db4c).
NFSU_TEST_DATA(garage_tried_lamps) {
    Career c = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_career_garage(flow);
    press(flow, {MenuKey::Accept, MenuKey::Right, MenuKey::Right, MenuKey::Accept});
    check(flow.screen() == Screen::Garage && !flow.tried_part(), "Accessories: no part is tried on");
    int lamps = 0;
    for (int entry = 0; entry < 5; ++entry) {
        press(flow, {MenuKey::Accept});
        const std::optional<CarSlot> tried = flow.tried_part();
        lamps += tried == CarSlot::Headlight || tried == CarSlot::Brakelight;
        press(flow, {MenuKey::Back, MenuKey::Right});
    }
    check(lamps == 2, "head lights and tail lights, found " + std::to_string(lamps));
}

// The bar marks what the last won event has unlocked, all the way to the part, and shows the level of a part.
NFSU_TEST_DATA(garage_marks_new_parts) {
    Career c = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_career_garage(flow);
    const CareerEvent* e = event_unlocking(c, kFrontBumperRow, 2);
    check(flow.screen() == Screen::Garage && e, "garage open, an event unlocks front bumpers of level 2");
    if (flow.screen() != Screen::Garage || !e) return;
    c.start_event(e->id);
    c.win_event(e->id, 1);
    check(c.new_part_level(kFrontBumperRow) == 2, "level 2 is new");

    const auto marked = [&] { return bar_shows(flow, "Unlocked_Icon"); };
    press(flow, {MenuKey::Right, MenuKey::Left});
    check(marked() && level_icon(flow) == 0, "hub: Visual is new, no level");
    press(flow, {MenuKey::Accept});
    check(marked() && level_icon(flow) == 0, "Visual: Body is new, no level");
    press(flow, {MenuKey::Accept});
    check(marked() && level_icon(flow) == 0, "Body: the front bumper is new, no level");
    press(flow, {MenuKey::Accept});
    check(!marked() && level_icon(flow) == string_hash("UPGRADE_LEVEL_STOCK"), "the stock bumper is not new");
    int fresh = 0, wrong = 0;
    for (size_t i = 0; i < 60; ++i) {
        const ShopItem* item = flow.garage().selected();
        if (!item) break;
        const std::string icon = item->level == 0   ? "UPGRADE_LEVEL_STOCK"
                                 : item->level >= 4 ? "UPGRADE_LEVEL_UNIQUE"
                                                    : "UPGRADE_LEVEL_" + std::to_string(item->level);
        fresh += marked();
        wrong += marked() != (item->level == 2) || level_icon(flow) != string_hash(icon);
        press(flow, {MenuKey::Right});
    }
    check(fresh > 0 && wrong == 0, "exactly the bumpers of level 2 are new, each part shows its level");

    // The next race makes all of it old.
    c.start_event(1);
    press(flow, {MenuKey::Back});
    check(!marked(), "nothing is new after the start of the next race");
}

// Doors and panels open with level 2, the hood with level 3.
NFSU_TEST_DATA(garage_marks_decal_zones) {
    Career c = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_career_garage(flow);
    const CareerEvent* e = event_unlocking(c, 1, 2);
    check(flow.screen() == Screen::Garage && e, "garage open, an event unlocks decals of level 2");
    if (flow.screen() != Screen::Garage || !e) return;
    c.win_event(e->id, 1);
    press(flow, {MenuKey::Accept, MenuKey::Right, MenuKey::Right, MenuKey::Right, MenuKey::Right});
    check(bar_shows(flow, "Unlocked_Icon"), "Visual: Decals are new");
    press(flow, {MenuKey::Accept});
    const char* const levels[] = {"1", "1", "2", "2", "2", "2", "3"};
    for (int zone = 0; zone < 7; ++zone) {
        check(bar_shows(flow, "Unlocked_Icon") == (zone >= 2 && zone <= 5) &&
                  level_icon(flow) == string_hash(std::string("UPGRADE_LEVEL_") + levels[zone]),
              "decal zone " + std::to_string(zone));
        press(flow, {MenuKey::Right});
    }
}

// The vinyls that the last race has reached, one group after the other until one is unlocked.
NFSU_TEST_DATA(garage_marks_new_vinyls) {
    Career c = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_career_garage(flow);
    check(flow.screen() == Screen::Garage, "garage open");
    if (flow.screen() != Screen::Garage) return;
    const auto visual_marked = [&] {
        press(flow, {MenuKey::Right, MenuKey::Left});
        return bar_shows(flow, "Unlocked_Icon");
    };
    c.start_event(1);
    check(!visual_marked(), "nothing is new");
    c.add_style_points(5000);
    check(visual_marked(), "5000 points unlock the first vinyls");
    c.add_style_points(1);
    check(!visual_marked(), "the next booking makes them old");
}

// What is new is kept in the save game and a save without the line loads.
NFSU_TEST(career_unlock_news) {
    CareerEvent first, second;
    first.id = 1;
    first.rewards = {{0, 9, 2}, {0, 16, 4}, {0, 17, 1}};
    second.id = 2;
    Career c({first, second});
    c.new_game("MIATA");
    check(c.new_part_level(9) == 0, "nothing is new in a new career");
    c.win_event(1, 1);
    check(
        c.new_part_level(9) == 2 && c.new_part_level(17) == 1 && c.new_part_level(16) == 0 && c.new_part_level(8) == 0,
        "the rewards of the won event are new, a unique performance part is not");
    c.add_style_points(500);
    c.mark_reward_vinyl();
    Career d({first, second});
    check(d.load(c.save()) && d.new_part_level(9) == 2 && d.news().style_from == 0 && d.news().reward_vinyl,
          "the save game keeps it");
    c.quit_event(2);
    check(c.new_part_level(9) == 2, "giving up forgets nothing");
    c.start_event(2);
    check(c.new_part_level(9) == 0 && c.news().style_from < 0 && !c.news().reward_vinyl, "the next race forgets it");
    c.win_event(1, 1);
    c.new_game("MIATA");
    check(c.new_part_level(9) == 0, "a new career forgets it");
    const std::string without = Career({first, second}).save();
    check(without.find("news ") == std::string::npos && d.load(without) && d.new_part_level(9) == 0,
          "a save without the line loads, nothing is new");
}

// Jedes angebotene Teil lässt sich anbauen, ohne dass Solids oder Texturen fehlen.
NFSU_TEST_DATA(garage_all_parts_assemble) {
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 0);
    c.win_event(113, 1);  // alles frei
    const CarCatalog catalog(game_dir);
    for (const char* name : {"MIATA", "SKYLINE", "FOCUS"}) {
        PartsShop shop(catalog.parts(), catalog.car(name), c, true);
        int built = 0, bad = 0;
        std::string first;
        auto build = [&](const ShopItem& item) {
            CarOptions o;
            o.parts = shop.preview(item);
            const CarAssembly a = assemble_car(catalog, name, o);
            ++built;
            // Zwei Lichtschlüssel ohne Ersatz sind bekannt (docs/module-car_visual.md, Karte 3495).
            const bool missing = std::any_of(a.missing_textures.begin(), a.missing_textures.end(),
                                             [](uint32_t h) { return h != 0xd563656d && h != 0x21551b25; });
            if (missing || !a.problems.empty()) {
                ++bad;
                if (first.empty())
                    first =
                        item.part->name + (a.problems.empty() ? std::string(" Textur fehlt") : ": " + a.problems[0]);
            }
        };
        using P = PartCategory;
        for (P p : {P::FrontBumper, P::RearBumper, P::Skirt, P::Spoiler, P::Hood, P::Roof, P::Headlight, P::Brakelight,
                    P::MufflerTip, P::WindowTint, P::Neon})
            for (const ShopItem& item : shop.items(p)) build(item);
        // Von jeder Felgenmarke das erste und letzte Rad, von jeder Lackart die erste Farbe.
        for (const CarPart* brand : shop.rim_brands()) {
            const std::vector<ShopItem> rims = shop.items(P::Rims, brand->part_hash);
            if (rims.size() > 1) build(rims[1]), build(rims.back());
        }
        for (int f = 0; f < kPaintFinishes; ++f) build(shop.items(P::Paint, paint_finish(f)).front());
        check(bad == 0, std::string(name) + ": " + std::to_string(built) + " Teile angebaut, " + std::to_string(bad) +
                            " mit Lücken " + first);
    }
}

// Tönung ändert das Scheibenmaterial, Neon bringt Textur und Farbe mit.
// The road behind the menu slows to 1 km/h on these pages only (Speed.exe 1.4, 0x50cd34 and 0x4dabc3).
NFSU_TEST_DATA(garage_choosing_rims) {
    Career c = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    check(!flow.garage().choosing_rims(), "not in the main menu");
    open_career_garage(flow);
    c.win_event(1, 1);  // prize money for the rims
    auto expect = [&](const char* package, bool rims) {
        const std::string open = flow.garage().package();
        check(open == package && flow.garage().choosing_rims() == rims, std::string(package) + ", open is " + open);
    };
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    expect("MU_GaragePartsCategoryVisual.fng", false);

    press(flow, {MenuKey::Back, MenuKey::Right});
    check(!flow.garage().choosing_rims(), "the entry Rims alone does not count");
    press(flow, {MenuKey::Accept});
    expect("MU_GarageRimsBrandBrowser.fng", true);
    press(flow, {MenuKey::Accept, MenuKey::Right});
    expect("MU_GaragePartsBrowser.fng", true);
    press(flow, {MenuKey::Accept, MenuKey::Accept});  // buy them: stock rims cannot be painted
    check(part_choice(c.garage().career, uint8_t(CarSlot::Wheel)) != 0, "rims bought");

    press(flow, {MenuKey::Back, MenuKey::Back});
    check(!flow.garage().choosing_rims(), "back on the page of the categories");
    press(flow, {MenuKey::Right, MenuKey::Right, MenuKey::Accept, MenuKey::Accept});
    expect("PC_ColorPicker.fng", false);  // paint of the body
    press(flow, {MenuKey::Back, MenuKey::Right});
    expect("MU_GaragePaintMod.fng", false);
    press(flow, {MenuKey::Accept});
    expect("PC_ColorPicker.fng", true);  // paint of the rims
    press(flow, {MenuKey::Back});
    expect("MU_GaragePaintMod.fng", false);
}

NFSU_TEST_DATA(garage_tint_and_neon) {
    Career c = load_career(game_dir);
    const CarCatalog catalog(game_dir);
    PartsShop shop(catalog.parts(), catalog.car("MIATA"), c, true);
    const std::vector<ShopItem> tint = shop.items(PartCategory::WindowTint);
    const std::vector<ShopItem> neon = shop.items(PartCategory::Neon);

    auto glass = [&](const CarPartChoices& parts) {
        CarOptions o;
        o.parts = parts;
        const CarAssembly a = assemble_car(catalog, "MIATA", o);
        float sum = 0;
        for (const CarPiece& p : a.pieces)
            for (const SurfaceLook& l : p.looks)
                if (l.translucent)
                    sum += l.material.diffuse_min[0] + l.material.diffuse_min[1] + l.material.diffuse_min[3];
        return sum;
    };
    check(glass({}) != glass(shop.preview(tint.back())), "Tönung ändert das Material der Scheiben");

    CarOptions o;
    check(assemble_car(catalog, "MIATA", o).neon.texture == 0, "Serie hat kein Neon");
    o.parts = shop.preview(neon[1]);  // Red Neon
    const CarAssembly red = assemble_car(catalog, "MIATA", o);
    check(red.neon.texture == string_hash("MIATA_NEON") && red.neon.colour[0] == 128 && red.neon.colour[3] == 32 &&
              red.neon.colour2[3] == 32,
          "Red Neon: Farbe und Alpha aus dem Teil");
    check((car_neon_argb(red.neon, 0, 1) >> 24) == 32 && (car_neon_argb(red.neon, 0, 1) >> 16 & 0xff) == 128,
          "ohne Puls bleibt die Farbe");
    o.parts = shop.preview(neon[13]);  // Red Neon Pulse
    const CarAssembly pulse = assemble_car(catalog, "MIATA", o);
    const uint32_t low = car_neon_argb(pulse.neon, 0, 1) >> 24, high = car_neon_argb(pulse.neon, 0.334f, 1) >> 24;
    check(low == 32 && high >= 63, "Puls: Alpha schwingt zwischen 32 und 64 (" + std::to_string(high) + ")");
}

namespace {

bool on_presets(const FrontEndFlow& flow) {
    return std::string(flow.garage().package()) == "MU_GaragePresets.fng";
}

std::string dialog_focus(const FrontEndFlow& flow) {
    return flow.dialog() && flow.dialog()->focus() >= 0
               ? flow.dialog()->package().objects[size_t(flow.dialog()->focus())].name
               : std::string();
}

void store_preset(FrontEndFlow& flow, const Career& c, const std::string& car) {
    const std::optional<CustomCarPreset>& slot = c.garage().presets[0];
    // Hub: Visual, Performance, Restore Custom Car (2), Store Custom Car (3).
    press(flow, {MenuKey::Right, MenuKey::Right, MenuKey::Right});
    check(flow.garage().index() == 3, "Store Custom Car is entry 3");
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::Garage && on_presets(flow) && flow.shown_car().empty(),
          "Store opens MU_GaragePresets.fng, an empty slot shows no car");
    check(text_of(flow.player(), "ModeTitle") == u"Store Custom Car" && text_of(flow.player(), "Presets") == u"Empty",
          "empty slot 0: Store heading, Empty");
    flow.take_save_request();
    press(flow, {MenuKey::Accept});  // empty slot 0: save without question
    check(!flow.dialog() && slot && slot->car == car && part_choice(slot->parts, 30) == 0x123456u &&
              slot->levels[kEnginePath] == 2 && slot->turbo_brand == 22 && flow.take_save_request(),
          "slot 0 saved the car, its parts and levels");
}

void restore_preset(FrontEndFlow& flow, Career& c, const std::string& car) {
    // Change the car, then restore slot 0; it asks first.
    set_part_choice(c.garage().rides[car], 30, 0x00abcdefu);
    c.garage().ride_levels[car][kEnginePath] = 0;
    c.garage().turbo_brands.erase(car);
    press(flow, {MenuKey::Back, MenuKey::Left});
    check(flow.garage().index() == 2, "Restore Custom Car is entry 2");
    press(flow, {MenuKey::Accept});
    check(on_presets(flow) && text_of(flow.player(), "ModeTitle") == u"Restore Custom Car",
          "Restore opens the list in load mode");
    check(flow.shown_car() == car && part_choice(flow.shown_parts(), 30) == 0x123456u,
          "the highlighted preset slot is previewed on the car");
    press(flow, {MenuKey::Right});
    check(flow.shown_car().empty() && flow.shown_parts().empty(), "an empty preset slot shows no car");
    press(flow, {MenuKey::Left});
    press(flow, {MenuKey::Accept});
    check(flow.dialog() != nullptr && dialog_focus(flow) == "button2",
          "restoring a stored car asks, Cancel preselected");
    press(flow, {MenuKey::Accept});  // Cancel is focused
    check(!flow.dialog() && part_choice(c.garage().rides[car], 30) == 0xabcdefu, "Cancel does not restore");
    press(flow, {MenuKey::Accept});
    press(flow, {MenuKey::Left});
    check(dialog_focus(flow) == "button1", "Left selects OK");
    press(flow, {MenuKey::Accept});
    check(!flow.dialog() && part_choice(c.garage().rides[car], 30) == 0x123456u &&
              c.garage().ride_levels[car][kEnginePath] == 2 && flow.levels()[kEnginePath] == 2 &&
              c.garage().turbo_brands[car] == 22 && on_presets(flow),
          "OK restores parts, levels and the turbo brand");
}

void replace_preset_asks(FrontEndFlow& flow) {
    // Saving over an occupied slot asks too.
    press(flow, {MenuKey::Back, MenuKey::Right});
    press(flow, {MenuKey::Accept});
    check(text_of(flow.player(), "ModeTitle") == u"Store Custom Car", "Store again");
    press(flow, {MenuKey::Accept});
    check(flow.dialog() != nullptr && dialog_focus(flow) == "button2", "occupied slot asks before replacing, Cancel");
    press(flow, {MenuKey::Back});
}

void restore_preset_of_another_car(FrontEndFlow& flow, Career& c, const std::string& car) {
    // A preset of the other car switches the selected car when restored.
    press(flow, {MenuKey::Back, MenuKey::Back});
    check(flow.screen() == Screen::RideSelect, "back to CUSTOMIZE RIDE car list");
    press(flow, {MenuKey::Right});
    const std::string other = flow.shown_car();
    check(other != car, "another car: " + other);
    press(flow, {MenuKey::Accept, MenuKey::Right, MenuKey::Right, MenuKey::Accept});
    check(on_presets(flow), "restore list of the other car");
    press(flow, {MenuKey::Accept, MenuKey::Left, MenuKey::Accept});
    check(flow.screen() == Screen::Garage && on_presets(flow) && flow.garage().car() == car &&
              flow.shown_car() == car && part_choice(c.garage().rides[car], 30) == 0x123456u,
          "restoring the preset switches back to its car and stays on the presets page");
    check(flow.levels()[kEnginePath] == 2, "with the levels of that car");
    press(flow, {MenuKey::Back, MenuKey::Back});
    check(flow.screen() == Screen::RideSelect && flow.shown_car() == car, "the car selection goes on with it");
}

}  // namespace

// Store and restore Custom Car in the hub of CUSTOMIZE RIDE (MU_GaragePresets, 0x4e7a40..0x4e8110): ten slots, the
// restore question, the car switch and the save lines.
NFSU_TEST_DATA(garage_presets) {
    Career c = load_career(game_dir);
    c.win_event(113, 1);  // finale won: every performance level is offered in CUSTOMIZE RIDE
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    const int customize = find_named(flow.player(), "Customize");
    for (int i = 0; i < 8 && flow.player().focus() != customize; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept});
    const std::string car = flow.shown_car();
    set_part_choice(c.garage().rides[car], 30, 0x00123456u);
    c.garage().ride_levels[car][kEnginePath] = 2;
    c.garage().turbo_brands[car] = 22;
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::Garage, "in the CUSTOMIZE RIDE garage");

    store_preset(flow, c, car);
    restore_preset(flow, c, car);
    replace_preset_asks(flow);
    restore_preset_of_another_car(flow, c, car);

    // The preset survives save and load.
    Career loaded = load_career(game_dir);
    check(loaded.load(c.save()) && loaded.garage().presets[0] && loaded.garage().presets[0]->car == car &&
              part_choice(loaded.garage().presets[0]->parts, 30) == 0x123456u &&
              loaded.garage().presets[0]->levels[kEnginePath] == 2 && !loaded.garage().presets[1],
          "preset 0 is in the save game");
}

// The lines of the slots, also those from before the levels were stored.
NFSU_TEST(garage_preset_save_lines) {
    Garage g;
    g.rides["RX7"] = {{uint8_t(30), 0xabcu}};
    g.ride_levels["RX7"][2] = 2;
    g.turbo_brands["RX7"] = 3;
    g.store_preset(9, "RX7");
    g.store_preset(2, "MIATA");
    const std::string line = "preset 9 RX7 3 30:00000abc 0 0 2 0 0 0 0 0 0 0 0";
    check(g.save().find(line + "\n") != std::string::npos && !g.empty(), "written");
    const auto load_line = [](Garage& garage, const std::string& text) {
        std::istringstream in(text);
        std::string key;
        bool known = false;
        in >> key;
        return garage.load_line(key, in, known) && known;
    };
    Garage loaded;
    check(load_line(loaded, line) && loaded.presets[9] && loaded.presets[9]->parts == g.presets[9]->parts &&
              loaded.presets[9]->levels == g.presets[9]->levels && loaded.presets[9]->turbo_brand == 3,
          "read with parts, levels and brand");
    check(load_line(loaded, "preset 2 MIATA 7 -") && loaded.presets[2] && loaded.presets[2]->parts.empty() &&
              loaded.presets[2]->levels == PerformanceLevels() && loaded.presets[2]->turbo_brand == 7,
          "an older line has no levels, and a stock car is a used slot too");
    for (const char* broken :
         {"preset 10 RX7 0 -", "preset 1 RX7 -1 -", "preset 1 RX7 0 30", "preset x RX7 0 -", "preset 1 RX7 0 - 0 0 2",
          "preset 1 RX7 0 - 0 0 9 0 0 0 0 0 0 0 0", "ridelevels RX7 0 0 2", "ridelevels RX7 0 0 -1 0 0 0 0 0 0 0 0"})
        check(!load_line(loaded, broken), std::string("refused: ") + broken);
}

// Every car of CUSTOMIZE RIDE keeps its own performance levels (0x5047db), saved in its own line.
NFSU_TEST_DATA(garage_ride_levels_per_car) {
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 0);
    c.win_event(113, 1);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    const int customize = find_named(flow.player(), "Customize");
    for (int i = 0; i < 8 && flow.player().focus() != customize; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept});
    const std::string first = flow.shown_car();
    press(flow, {MenuKey::Accept, MenuKey::Right, MenuKey::Accept});
    check(flow.screen() == Screen::Tuning && flow.levels()[kEnginePath] == 0, "tuning of the first car");
    press(flow, {MenuKey::Right, MenuKey::Accept, MenuKey::Accept, MenuKey::Accept});
    check(flow.screen() == Screen::Tuning && flow.levels()[kEnginePath] == 1, "engine level 1 fitted");
    check(c.garage().ride_levels[first][kEnginePath] == 1, "stored per car");

    press(flow, {MenuKey::Back, MenuKey::Back});
    check(flow.screen() == Screen::RideSelect && flow.shown_car() == first && flow.levels()[kEnginePath] == 1,
          "back in the car list, levels kept");
    press(flow, {MenuKey::Right});
    const std::string second = flow.shown_car();
    check(second != first && flow.levels()[kEnginePath] == 0, "the next car starts stock");
    press(flow, {MenuKey::Left});
    check(flow.shown_car() == first && flow.levels()[kEnginePath] == 1, "the first car keeps its engine");

    const std::string save = c.save();
    check(save.find("ridelevels " + first) != std::string::npos, "ridelevels line in the save");
    Career loaded = load_career(game_dir);
    check(loaded.load(save) && loaded.garage().ride_levels[first][kEnginePath] == 1 &&
              loaded.garage().ride_levels.count(second) == 0,
          "levels come back with the save");
}

// Engine bay part (slot 12) follows the engine level; caliper and engine paint depend on the fitted levels of the car.
NFSU_TEST_DATA(garage_engine_bay_and_paint_levels) {
    const CarCatalog catalog(game_dir);
    auto engine = [&](int level) {
        CarOptions o;
        o.engine_level = level;
        const CarAssembly a = assemble_car(catalog, "MIATA", o);
        for (const CarPiece& p : a.pieces)
            if (p.slot == CarSlot::Engine) return a.solids[p.solid].hash;
        return uint32_t(0);
    };
    const uint32_t stock = engine(0), two = engine(2);
    check(two != 0 && two != stock, "engine level 2 changes the engine bay (slot 12)");
    Career c = load_career(game_dir);
    PartsShop ride(catalog.parts(), catalog.car("MIATA"), c, false);
    check(!ride.area_paintable(PaintArea::Engine) && !ride.area_paintable(PaintArea::Calipers),
          "stock levels: engine bay and calipers cannot be painted");
    c.garage().ride_levels["MIATA"][kEnginePath] = 2;
    c.garage().ride_levels["MIATA"][kBrakePath] = 1;
    check(ride.area_paintable(PaintArea::Engine) && ride.area_paintable(PaintArea::Calipers),
          "the car's own engine and brake levels open the paint areas");
    check(upgrade_blurb_hash(2, 0) == string_hash("MOD_DESC_STOCK") &&
              upgrade_blurb_hash(2, 1) == string_hash("MOD_DESC_ENG_EXHAUST_1") &&
              upgrade_blurb_hash(6, 2) == string_hash("MOD_DESC_TRANS_2"),
          "blurb keys of the performance tuner");
}
