// Farben, Vinyls und Aufkleber (Karte 3555): Regeln ohne Grafik (game/parts_shop.h, game/livery_shop.h), Spielstand,
// Zusammenbau der Autos und der Weg durch die Originalpakete.
#include <algorithm>
#include <set>
#include <string>

#include "assets/car_livery.h"
#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "assets/style_rewards.h"
#include "assets/texture_pack.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "game/livery_shop.h"
#include "game/parts_shop.h"
#include "scene/car_model.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

struct Data {
    CarPartDatabase parts;
    std::vector<CarTypeInfo> cars;
    std::vector<StyleReward> rewards;
    Career career;

    const CarTypeInfo& car(const std::string& name) const {
        return *std::find_if(cars.begin(), cars.end(), [&](const CarTypeInfo& c) { return c.name == name; });
    }
};

Data load(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    return Data{CarPartDatabase::load(globalb), load_car_types(globalb), load_style_rewards(globalb),
                Career(load_career_events(frontb), load_upgrade_prices(frontb))};
}

// Alle Events gewinnen, die eine Belohnung {0, row, level} nennen (nicht das Finale).
void unlock(Career& c, uint32_t row, uint32_t level) {
    for (const CareerEvent& e : c.events())
        for (const CareerReward& r : e.rewards)
            if (r.kind == 0 && r.value == row && r.arg == level) c.win_event(e.id, 1);
}

void press(FrontEndFlow& flow, std::initializer_list<MenuKey> keys) {
    for (MenuKey k : keys) {
        flow.press(k);
        flow.update(16);
    }
}

// Von "Hauptmenü" über GO UNDERGROUND und CUSTOMIZE in die Garage, dann Visual und der Eintrag "entry".
void open_visual(FrontEndFlow& flow, int entry) {
    flow.set_skip_prolog(true);  // Entwicklerschalter des Originals: GO UNDERGROUND ohne Prolog
    press(flow, {MenuKey::Up, MenuKey::Accept});
    const int customize = find_named(flow.player(), "CUSTOMIZE");
    for (int i = 0; i < 6 && flow.player().focus() != customize; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    for (int i = 0; i < entry; ++i) press(flow, {MenuKey::Right});
    press(flow, {MenuKey::Accept});
}

std::u16string text_of(const PackagePlayer& p, const char* name) {
    const int o = find_named(p, name);
    return o >= 0 && p.state(size_t(o)).has_text ? p.state(size_t(o)).text : std::u16string();
}

bool shown(const PackagePlayer& p, const char* name) {
    const int o = find_named(p, name);
    return o >= 0 && p.state(size_t(o)).visible;
}

// Colour that the bar offers on the page of the decal brands, not the one on the car; "twice" when the page writes its
// own text over it.
std::string decal_caption(const FrontEndFlow& flow) {
    if (!flow.bar()) return "no bar";
    if (shown(flow.player(), "DecalColorText")) return "twice";
    const bool white = shown(*flow.bar(), "DecalColor_text_01"), black = shown(*flow.bar(), "DecalColor_text_02");
    if (white && black) return "both";
    if (shown(*flow.bar(), "DecalColor_hotkey") != (white || black)) return "key and text differ";
    return white ? "white" : black ? "black" : "none";
}

void collect_thumbs(const PackagePlayer& p, std::set<uint32_t>& out) {
    uint32_t thumb = feng_hash("thumb");  // ohne const: sonst meldet v141 den Überlauf der Hashrechnung (C4307)
    for (size_t i = 0; i < p.object_count(); ++i)
        if (p.package().objects[i].hash == thumb && p.state(i).visible && p.state(i).texture_hash)
            out.insert(p.state(i).texture_hash);
}

// From the zones with a decal on the windshield: the ends of the brand list (0x5125f0), then "Remove Decal".
void check_brand_ends_and_removal(FrontEndFlow& flow, Career& c) {
    press(flow, {MenuKey::Accept});
    const auto run = [&](MenuKey key) {
        for (int i = 0; i < 80; ++i) press(flow, {key});
        return flow.garage().index();
    };
    const size_t last = run(MenuKey::Right);
    press(flow, {MenuKey::Right});
    check(last > 0 && flow.garage().index() == last, "Right on the last brand changes nothing");
    run(MenuKey::Left);
    press(flow, {MenuKey::Left});
    check(flow.garage().index() == 0, "Left on Remove Decal changes nothing");
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(part_choice(c.garage().career, 67) == 0 && std::string(flow.garage().package()) == "MU_GarageDecals_Zone.fng",
          "after removing, the decal is gone and the zones are open");
}

}  // namespace

NFSU_TEST(livery_save_lines) {
    Career a({});
    a.new_game("MIATA", 1, 0);
    a.add_style_points(12345);
    a.garage().buy_paint_level(3);
    a.garage().career = {{uint8_t(34), 0x10u}, {uint8_t(54), 0x20u}, {uint8_t(38), 0x30u}, {uint8_t(41), 0x40u},
                         {uint8_t(20), 0x50u}, {uint8_t(67), 0x60u}, {uint8_t(19), 0x70u}, {uint8_t(114), 0x80u}};
    Career b({});
    check(b.load(a.save()) && b.garage().career == a.garage().career && b.style_points() == 12345 &&
              b.garage().paint_level_bought(3) && !b.garage().paint_level_bought(2),
          "Farben, Vinyls, Aufkleber, Farbstufen und Style-Punkte überstehen Speichern und Laden");
    // Stand von vor Karte 3555: keine der neuen Zeilen.
    Career old({});
    old.new_game("MIATA", 1, 0);
    const std::string text = old.save();
    check(text.find("style") == std::string::npos && text.find("paintlevels") == std::string::npos && b.load(text) &&
              b.style_points() == 0 && b.garage().paint_levels == 0,
          "ein Stand ohne die Zeilen lädt mit null Punkten und ohne gekaufte Stufen");
}

NFSU_TEST_DATA(livery_paint_rules) {
    Data d = load(game_dir);
    Career& c = d.career;
    c.new_game("MIATA", 1, 9500);
    PartsShop shop(d.parts, d.car("MIATA"), c, true);

    check(shop.paint_groups(PaintArea::Body).size() == 1, "zu Beginn nur GLOSS");
    std::vector<ShopItem> gloss = shop.colours(paint_finish(0), paint_slot(PaintArea::Body));
    const auto locked = std::count_if(gloss.begin(), gloss.end(), [](const ShopItem& i) { return i.locked; });
    check(gloss.size() == 60 && locked == 50, "Stufe 1 hat zehn freie Farben, 2 und 3 sind gesperrt");

    unlock(c, 0, 2);
    check(shop.paint_groups(PaintArea::Body).size() == 2, "mit Stufe 2 kommt METALLIC dazu");
    gloss = shop.colours(paint_finish(0), paint_slot(PaintArea::Body));
    const ShopItem two = gloss[10];
    check(!two.locked && two.buy_level && two.tag == 600 && two.price == 0, "Stufe 2 muss erst gekauft werden");
    const float cash = c.cash();
    check(shop.preview(two) == shop.installed() && shop.install(two) == Purchase::Locked,
          "ohne die Stufe keine Vorschau und kein Einbau");
    shop.buy_colour_level(2);
    gloss = shop.colours(paint_finish(0), paint_slot(PaintArea::Body));
    check(c.cash() == cash && !gloss[10].buy_level && shop.install(gloss[10]) == Purchase::Installed &&
              part_choice(c.garage().career, 30) == gloss[10].choice,
          "die Stufe kostet kein Geld, danach ist die Farbe eingebaut");

    // Teilefarben nur an Teilen über Serie.
    check(!shop.area_paintable(PaintArea::Spoiler) && !shop.area_paintable(PaintArea::Rims) &&
              !shop.area_paintable(PaintArea::Muffler),
          "Serienteile lassen sich nicht färben");
    const std::vector<ShopItem> spoilers = shop.items(PartCategory::Spoiler);
    check(shop.install(spoilers[1]) == Purchase::Bought && shop.area_paintable(PaintArea::Spoiler),
          "ein gekaufter Spoiler lässt sich färben");
    const std::vector<ShopItem> rim_paint = shop.colours(string_hash("RIM"), paint_slot(PaintArea::Rims));
    check(rim_paint.size() == 60 && rim_paint[0].slot == 41, "60 Felgenfarben für Slot 41");

    // CUSTOMIZE RIDE zeigt nur gekaufte Stufen.
    PartsShop ride(d.parts, d.car("MIATA"), c, false);
    check(ride.colour_level_open(2) && !ride.colour_level_open(3), "RIDE: Stufe 2 gekauft, Stufe 3 nicht");
}

NFSU_TEST_DATA(livery_vinyl_rules) {
    Data d = load(game_dir);
    Career& c = d.career;
    c.new_game("MIATA", 1, 9500);
    PartsShop parts(d.parts, d.car("MIATA"), c, true);
    LiveryShop shop(parts, d.rewards);
    check(d.rewards.size() == 114, "114 Zeilen in GLOBALB 0x34a08");

    std::vector<ShopItem> tear = shop.vinyls(0, 0);
    check(tear.size() == 39 && tear[0].locked && !shop.group_unlocked(0), "ohne Style-Punkte ist alles gesperrt");
    check(shop.vinyls(16, 0).empty() && shop.vinyls(15, 0).empty(), "Marken und Einzelstücke zeigen nur Freies");
    PartsShop ride_parts(d.parts, d.car("MIATA"), c, false);
    check(!LiveryShop(ride_parts, d.rewards).any_vinyl_listed(), "CUSTOMIZE RIDE hat dann keinen Vinyleintrag");

    c.add_style_points(5000);  // TEAR1
    tear = shop.vinyls(0, 0);
    const auto open = std::count_if(tear.begin(), tear.end(), [](const ShopItem& i) { return !i.locked; });
    check(open == 25 && !tear[0].locked && tear[0].slot == 34 && tear[0].price == 0,
          "5000 Punkte geben TEAR Stufe 1 frei, Menüebene 1 ist Slot 34");
    c.add_style_points(2000000);
    check(shop.vinyls(16, 0).size() == 52 && shop.vinyls(17, 0).size() == 5, "alle Marken und die Karosserievinyls");

    const float cash = c.cash();
    tear = shop.vinyls(0, 0);
    check(shop.install_vinyl(tear[0], 0) && c.cash() == cash, "ein Vinyl kostet nichts");
    const CarPart* colour2 = d.parts.find_by_name(CarSlot::BasePaint, "VINYL_L1_COLOR02");
    check(colour2 && part_choice(c.garage().career, 34) == tear[0].choice &&
              part_choice(c.garage().career, 54) == colour2->part_hash && part_choice(c.garage().career, 57) != 0,
          "Einbau setzt die vier Vorgabefarben");
    check(shop.install_vinyl(tear[0], 2) && !shop.layer_vinyl(0) && shop.layer_vinyl(2),
          "dasselbe Vinyl steht nur in einer Ebene");
    shop.swap_layers(2, 3);
    check(shop.layer_vinyl(3) && !shop.layer_vinyl(2) && part_choice(c.garage().career, vinyl_colour_slot(3, 0)) != 0 &&
              part_choice(c.garage().career, vinyl_colour_slot(2, 0)) == 0,
          "Ebenen tauschen samt Farben");
    const std::vector<CarVinylLayer> layers = car_vinyl_layers(d.parts, "MIATA", c.garage().career);
    check(layers.size() == 1 && layers[0].colours[0] != nullptr, "die Lackhaut bekommt Ebene und Farben");
    shop.remove_vinyl(3);
    check(car_vinyl_layers(d.parts, "MIATA", c.garage().career).empty() && c.garage().career.empty(),
          "entfernt bleibt nichts zurück");
}

// Namensliste 0x4e2680: die 17 versteckten Einzelstücke stehen nie in der Liste.
NFSU_TEST_DATA(livery_hidden_uniques) {
    Data d = load(game_dir);
    Career& c = d.career;
    c.new_game("MIATA", 1, 9500);
    PartsShop parts(d.parts, d.car("MIATA"), c, true);
    LiveryShop shop(parts, d.rewards);

    std::set<uint32_t> hidden;
    int elsewhere = 0, with_reward = 0;
    for (const CarPart& p : d.parts.parts()) {
        if (!vinyl_hidden(p)) continue;
        hidden.insert(p.part_hash);
        elsewhere += p.slot != 31 || p.sub != 15;
        with_reward += int(std::count_if(d.rewards.begin(), d.rewards.end(),
                                         [&](const StyleReward& r) { return r.value == p.part_hash; }));
    }
    check(hidden.size() == 17 && elsewhere == 0,
          "17 Namen, jeder ein Einzelstück-Vinyl: " + std::to_string(hidden.size()));
    check(with_reward == 0, "keines hat eine Style-Belohnung");

    // Auch im Besitz bleiben sie draußen, ein anderes Einzelstück im Besitz erscheint.
    const CarPart* open = nullptr;
    for (const CarPart& p : d.parts.parts()) {
        if (p.slot != 31 || p.sub != 15) continue;
        c.garage().owned.insert(Garage::owned_key(31, p.part_hash));
        if (!vinyl_hidden(p)) open = &p;
    }
    const std::vector<ShopItem> list = shop.vinyls(15, 0);
    size_t shown_hidden = 0;
    for (const ShopItem& i : list) shown_hidden += hidden.count(i.part->part_hash);
    check(open && shown_hidden == 0 && list.size() == 42 - 17,
          "von 42 Einzelstücken " + std::to_string(list.size()) + " in der Liste, keins versteckt");
}

NFSU_TEST_DATA(livery_decal_rules) {
    Data d = load(game_dir);
    Career& c = d.career;
    c.new_game("MIATA", 1, 9500);
    PartsShop parts(d.parts, d.car("MIATA"), c, true);
    LiveryShop shop(parts, d.rewards);

    check(shop.zone_unlocked(DecalZone::Windshield) && !shop.zone_unlocked(DecalZone::LeftDoor) &&
              !shop.zone_unlocked(DecalZone::Hood),
          "zu Beginn nur die Scheiben");
    unlock(c, 1, 2);
    check(shop.zone_unlocked(DecalZone::LeftDoor) && !shop.zone_unlocked(DecalZone::Hood), "Stufe 2: Türen");
    unlock(c, 1, 3);
    check(shop.zone_unlocked(DecalZone::Hood), "Stufe 3: Haube");

    const std::vector<DecalBrand> brands = shop.decal_brands();
    size_t complete = 0, icons = 0;
    std::string without;
    std::set<uint32_t> textures;
    for (const TextureImage& t : load_texture_packs(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))))
        textures.insert(t.hash);
    for (const DecalBrand& b : brands) {
        complete += b.white && b.black;
        icons += textures.count(feng_hash(b.icon));
        if (!textures.count(feng_hash(b.icon))) without += " " + b.icon;
    }
    check(
        brands.size() == 11 && complete == 11 && icons == 11,
        "elf Marken mit Schwarz, Weiß und Symbol (" + std::to_string(brands.size()) + ", ohne Symbol:" + without + ")");
    check(shop.layouts(DecalZone::Hood).size() == 2 && shop.layouts(DecalZone::LeftPanel).size() == 2 &&
              shop.layouts(DecalZone::Windshield).size() == 1 &&
              shop.layouts(DecalZone::Hood)[0]->name.find("SMALL") == std::string::npos,
          "Haube und Seitenteile haben zwei Layouts, MEDIUM zuerst");

    const float cash = c.cash();
    shop.install_decal(DecalZone::Hood, 1, 7, brands[0].white);
    check(c.cash() == cash && part_choice(c.garage().career, 19) != 0 && part_choice(c.garage().career, 66) != 0,
          "Haube Layout 2 Platz 8: Slots 19 und 66, kostenlos");
    check(shop.layout_conflicts(DecalZone::Hood, 0) && !shop.layout_conflicts(DecalZone::Hood, 1),
          "anderes Layout kollidiert");
    shop.install_decal(DecalZone::Hood, 1, 7, nullptr);
    check(c.garage().career.empty(), "der letzte entfernte Aufkleber räumt die Zone");

    // Eine eigene Haube nimmt die Haubenaufkleber mit.
    shop.install_decal(DecalZone::Hood, 0, 0, brands[0].black);
    c.win_event(113, 1);
    const std::vector<ShopItem> hoods = parts.items(PartCategory::Hood);
    parts.install(hoods[1]);
    check(shop.custom_hood() && part_choice(c.garage().career, 19) == 0 && part_choice(c.garage().career, 59) == 0,
          "neue Haube entfernt die Haubenaufkleber");

    // Nach dem Finale stehen alle Marken im Angebot, auch sie mit Symbol und beiden Farben.
    std::string incomplete;
    const std::vector<DecalBrand> all = shop.decal_brands();
    for (const DecalBrand& b : all)
        if (!b.white || !b.black || !textures.count(feng_hash(b.icon)))
            incomplete += " [" + (b.white ? b.white->name : std::string("-")) + " " + b.icon + "]";
    check(all.size() > brands.size() && incomplete.empty(),
          std::to_string(all.size()) + " Marken nach dem Finale, unvollständig:" + incomplete);
}

// Das gebaute Auto zeigt Teilefarben, Felgenfarbe, Vinyl und Aufkleber, ohne dass Texturen fehlen.
NFSU_TEST_DATA(livery_car_assembly) {
    Data d = load(game_dir);
    Career& c = d.career;
    c.new_game("MIATA", 1, 0);
    c.win_event(113, 1);
    c.add_style_points(3000000);
    const CarCatalog catalog(game_dir);
    PartsShop shop(catalog.parts(), catalog.car("MIATA"), c, false);
    LiveryShop livery(shop, d.rewards);

    auto build = [&]() {
        CarOptions o;
        o.parts = shop.installed();
        return assemble_car(catalog, "MIATA", o);
    };
    auto skin = [](const CarAssembly& a) -> const TextureImage* {
        for (const TextureImage& t : a.textures)
            if (t.name.find("MIATA_SKIN1_") == 0) return &t;
        return nullptr;
    };
    auto pixel = [](const TextureImage& t, int x, int y) {
        const uint8_t* p = &t.pixels[(size_t(y) * t.width + size_t(x)) * 4];
        return uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0];
    };
    auto shine = [](const CarAssembly& a, CarSlot slot) {
        float sum = 0;
        for (const CarPiece& p : a.pieces)
            if (p.slot == slot)
                for (const SurfaceLook& l : p.looks)
                    sum += l.material.diffuse_min[0] + l.material.diffuse_range[0] + l.material.specular_power +
                           l.material.envmap_min[0] + l.material.specular_range[1];
        return sum;
    };

    shop.install(shop.items(PartCategory::Spoiler)[1]);
    for (const CarPart* brand : shop.rim_brands()) {
        const std::vector<ShopItem> rims = shop.items(PartCategory::Rims, brand->part_hash);
        if (rims.size() > 1) {
            shop.install(rims[1]);
            break;
        }
    }
    const CarAssembly plain = build();
    const TextureImage* before = skin(plain);
    check(before && before->width == 512 && pixel(*before, 505, 510) == pixel(*before, 509, 510),
          "ohne Teilefarben haben alle Blöcke die Grundfarbe");
    if (!before) return;

    const std::vector<ShopItem> spoiler_paint = shop.colours(paint_finish(0), paint_slot(PaintArea::Spoiler));
    const std::vector<ShopItem> engine_paint = shop.colours(string_hash("HOSE"), paint_slot(PaintArea::Engine));
    const std::vector<ShopItem> rim_paint = shop.colours(string_hash("RIM"), paint_slot(PaintArea::Rims));
    shop.install(spoiler_paint[47]);
    shop.install(engine_paint[45]);
    shop.install(rim_paint[44]);
    const CarAssembly painted = build();
    const TextureImage* after = skin(painted);
    const CarPart& s = *spoiler_paint[47].part;
    const uint32_t wanted = s.attribute_or(car_attr::Red, 0) << 16 | s.attribute_or(car_attr::Green, 0) << 8 |
                            s.attribute_or(car_attr::Blue, 0);
    check(after != nullptr, "das lackierte Auto hat eine Lackhaut");
    if (!after) return;
    check(pixel(*after, 505, 510) == wanted && pixel(*after, 509, 510) != pixel(*before, 509, 510) &&
              after->name != before->name,
          "Spoiler- und Motorfarbe stehen in ihren Blöcken der Lackhaut");
    check(shine(painted, CarSlot::Spoiler) != shine(plain, CarSlot::Spoiler) &&
              shine(painted, CarSlot::Wheel) != shine(plain, CarSlot::Wheel),
          "Spoiler und Felgen bekommen das Material ihrer Farbe");
    const bool rim_texture = std::any_of(painted.textures.begin(), painted.textures.end(),
                                         [](const TextureImage& t) { return t.name.find("MIATA_RIM_") == 0; });
    check(rim_texture, "die Felgenfarbe mischt die Radtextur");

    const std::vector<ShopItem> stripes = livery.vinyls(2, 0);
    livery.install_vinyl(stripes[0], 0);
    livery.install_decal(DecalZone::Hood, 0, 0, livery.decal_brands()[0].white);
    livery.install_decal(DecalZone::LeftDoor, 0, 2, livery.decal_brands()[1].black);
    const CarAssembly full = build();
    const TextureImage* vinyl = skin(full);
    check(vinyl && vinyl->pixels != after->pixels, "das Vinyl liegt in der Lackhaut");
    // Die erste Vinylfarbe muss sichtbar werden (Karte 3555: Kanalreihenfolge von VINYLS.BIN).
    const CarPart* yellow = d.parts.find_by_name(CarSlot::BasePaint, "VINYL_L1_COLOR05");
    set_part_choice(c.garage().rides["MIATA"], vinyl_colour_slot(0, 0), yellow->part_hash);
    const CarAssembly coloured = build();
    const uint32_t rgb = yellow->attribute_or(car_attr::Red, 0) << 16 | yellow->attribute_or(car_attr::Green, 0) << 8 |
                         yellow->attribute_or(car_attr::Blue, 0);
    size_t painted_pixels = 0;
    if (const TextureImage* t = skin(coloured))
        for (int y = 0; y < t->height; ++y)
            for (int x = 0; x < t->width; ++x) {
                // Die Vinyls sind teils mit 254 statt 255 gemalt, der Mischer schneidet ab: ein paar Stufen Spiel.
                const uint32_t p = pixel(*t, x, y);
                bool same = true;
                for (int k = 0; k < 24; k += 8) same = same && std::abs(int(p >> k & 0xff) - int(rgb >> k & 0xff)) <= 4;
                painted_pixels += same;
            }
    check(painted_pixels > 1000, "die gewählte Vinylfarbe steht in der Lackhaut: " + std::to_string(painted_pixels));
    size_t decals = 0;
    for (const CarPiece& p : full.pieces)
        if (car_decal_zone(int(p.slot)) >= 0)
            for (const SurfaceLook& l : p.looks) decals += l.texture != 0 && catalog.has_texture(l.texture);
    check(decals >= 2, "zwei Aufkleber mit Textur am Auto (" + std::to_string(decals) + ")");
    const bool missing = std::any_of(full.missing_textures.begin(), full.missing_textures.end(), [](uint32_t h) {
        for (int k = 1; k <= 8; ++k)
            if (h == string_hash("DUMMY_DECAL" + std::to_string(k))) return false;
        return h != 0xd563656d && h != 0x21551b25;
    });
    check(!missing && full.problems.empty(),
          "keine fehlenden Texturen, keine Probleme " + (full.problems.empty() ? std::string() : full.problems[0]));
}

NFSU_TEST_DATA(garage_paint_screens) {
    Data d = load(game_dir);
    Career& c = d.career;
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_visual(flow, 3);  // Paint
    check(flow.screen() == Screen::Garage && std::string(flow.garage().package()) == "MU_GaragePaintMod.fng",
          "Paint öffnet das Lackmenü");
    if (flow.screen() != Screen::Garage) return;
    c.win_event(1, 1);

    press(flow, {MenuKey::Right, MenuKey::Accept});  // Felgen, noch Serie
    check(flow.dialog() != nullptr, "Serienfelgen: Meldung");
    press(flow, {MenuKey::Accept, MenuKey::Left, MenuKey::Accept});  // Base
    check(std::string(flow.garage().package()) == "PC_ColorPicker.fng", "Base öffnet die Farbwahl");
    press(flow, {MenuKey::Right});
    const ShopItem* item = flow.garage().selected();
    check(item && !item->locked && !item->buy_level, "eine Farbe der Stufe 1");
    if (!item) return;
    const uint32_t colour = item->choice;
    check(part_choice(flow.shown_parts(), 30) == colour && c.garage().career.empty(), "Vorschau am 3D-Auto");
    const size_t at = flow.garage().index();
    for (int i = 0; i < 12; ++i) press(flow, {MenuKey::Left});
    press(flow, {MenuKey::Up});
    check(flow.garage().index() == 0, "the table stops at its first field (0x4dc280)");
    for (int i = 0; i < 12; ++i) press(flow, {MenuKey::Right});
    check(flow.garage().index() == 9, "a row ends at its tenth field, no way round into the next");
    for (size_t i = at; i < 9; ++i) press(flow, {MenuKey::Left});
    flow.take_save_request();
    press(flow, {MenuKey::Accept});
    check(flow.dialog() != nullptr, "Rückfrage Apply this Paint?");
    press(flow, {MenuKey::Back});
    check(part_choice(c.garage().career, 30) == 0, "Nein lässt den Lack");
    const float cash = c.cash();
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(part_choice(c.garage().career, 30) == colour && c.cash() == cash && flow.take_save_request(),
          "Ja lackiert, kostenlos, und speichert");

    // Stufe 2: erst die Stufe kaufen, dann die Farbe.
    press(flow, {MenuKey::Back});
    unlock(c, 0, 2);
    const float prizes = c.cash();  // die Siege bringen Preisgeld
    press(flow, {MenuKey::Accept, MenuKey::Down});
    item = flow.garage().selected();
    check(item && item->level == 2 && item->buy_level, "zweite Reihe: Stufe 2, noch nicht gekauft");
    check(text_of(flow.player(), "Price_2") == u"$$600", "Preis der Stufe im Paket");
    check(part_choice(flow.shown_parts(), 30) == colour, "keine Vorschau vor dem Kauf der Stufe");
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    item = flow.garage().selected();
    check(c.garage().paint_level_bought(2) && c.cash() == prizes && item && !item->buy_level &&
              part_choice(flow.shown_parts(), 30) == item->choice,
          "Stufe gekauft ohne Geld, jetzt mit Vorschau");
    press(flow, {MenuKey::Customize});
    check(text_of(flow.player(), "ColorCategoryHeader") == u"Metallic Paint", "C wechselt zu Metallic");
}

NFSU_TEST_DATA(garage_vinyl_screens) {
    Data d = load(game_dir);
    Career& c = d.career;
    c.add_style_points(700000);  // bis TEAR2
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_visual(flow, 5);  // Vinyl
    auto package = [&]() { return std::string(flow.garage().package()); };
    check(flow.screen() == Screen::Garage && package() == "MU_GarageVinylLayerV2.fng", "Vinyl öffnet die Ebenen");
    if (flow.screen() != Screen::Garage) return;
    c.add_style_points(700000);

    press(flow, {MenuKey::Accept});
    check(package() == "MU_GarageVinylType.fng", "leere Ebene: Art wählen");
    press(flow, {MenuKey::Accept});
    check(package() == "MU_GarageVinylGroup.fng", "SIDE: Gruppe wählen");
    press(flow, {MenuKey::Accept});
    check(package() == "MU_GarageVinylBrowser.fng", "TEAR: Liste");
    const ShopItem* item = flow.garage().selected();
    check(item && !item->locked && item->part->name == "TEAR 1", "TEAR 1 markiert");
    if (!item) return;
    const uint32_t vinyl = item->choice;
    check(part_choice(flow.shown_parts(), 34) == vinyl && part_choice(flow.shown_parts(), 54) != 0 &&
              c.garage().career.empty(),
          "Vorschau mit Vorgabefarben");
    flow.take_save_request();
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(package() == "MU_GarageVinylLayerV2.fng" && part_choice(c.garage().career, 34) == vinyl &&
              flow.take_save_request(),
          "eingebaut, zurück bei den Ebenen");

    // Farbe ändern.
    const uint32_t first = part_choice(c.garage().career, 54);
    press(flow, {MenuKey::Customize});
    check(package() == "PC_ColorPicker.fng", "C öffnet die Vinylfarben");
    press(flow, {MenuKey::Right, MenuKey::Right, MenuKey::Accept, MenuKey::Accept});
    check(package() == "MU_GarageVinylLayerV2.fng" && part_choice(c.garage().career, 54) != first, "neue Farbe");

    press(flow, {MenuKey::Left});
    check(flow.garage().index() == 0, "Left on the first layer changes nothing (0x4e352f)");
    for (int i = 0; i < 5; ++i) press(flow, {MenuKey::Right});
    check(flow.garage().index() == 3, "Right on the last layer changes nothing (0x4e36a0)");
    for (int i = 0; i < 3; ++i) press(flow, {MenuKey::Left});

    // Ebene tauschen, ersetzen oder entfernen.
    press(flow, {MenuKey::Down});
    check(part_choice(c.garage().career, 33) == vinyl && part_choice(c.garage().career, 34) == 0,
          "Ab schiebt das Vinyl in die nächste Ebene");
    press(flow, {MenuKey::Accept});
    check(flow.dialog() != nullptr, "belegte Ebene: Ersetzen oder Entfernen");
    press(flow, {MenuKey::Back});
    check(part_choice(c.garage().career, 33) == vinyl, "Rücktaste ändert nichts");
    press(flow, {MenuKey::Accept, MenuKey::Right, MenuKey::Accept});
    check(c.garage().career.empty() && package() == "MU_GarageVinylLayerV2.fng", "REMOVE leert die Ebene");
}

NFSU_TEST_DATA(garage_decal_screens) {
    Data d = load(game_dir);
    Career& c = d.career;
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_visual(flow, 4);  // Decals
    auto package = [&]() { return std::string(flow.garage().package()); };
    check(flow.screen() == Screen::Garage && package() == "MU_GarageDecals_Zone.fng", "Decals öffnet die Zonen");
    if (flow.screen() != Screen::Garage) return;

    press(flow, {MenuKey::Right, MenuKey::Right, MenuKey::Accept});  // linke Tür, noch gesperrt
    check(package() == "MU_GarageDecals_Zone.fng", "gesperrte Zone bleibt zu");
    press(flow, {MenuKey::Left, MenuKey::Left, MenuKey::Accept});  // Frontscheibe
    check(package() == "MU_GarageDecals_Brand.fng", "Scheibe: gleich die Marke");
    check(decal_caption(flow) == "none", "Remove Decal has no colour");
    press(flow, {MenuKey::Customize, MenuKey::Right});
    check(decal_caption(flow) == "black", "white on the car, the key does nothing on Remove Decal");
    press(flow, {MenuKey::Customize});
    check(decal_caption(flow) == "white", "C puts black on the car");
    press(flow, {MenuKey::Left});
    check(decal_caption(flow) == "none", "back on Remove Decal: no colour");
    press(flow, {MenuKey::Right});
    check(decal_caption(flow) == "white", "the colour stays");
    const uint32_t shown = part_choice(flow.shown_parts(), 67);
    check(shown != 0 && c.garage().career.empty(), "Vorschau am 3D-Auto");
    flow.take_save_request();
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(part_choice(c.garage().career, 67) == shown && part_choice(c.garage().career, 20) != 0 &&
              flow.take_save_request(),
          "Aufkleber mit Zonenteil eingebaut und gespeichert");
    check(package() == "MU_GarageDecals_Zone.fng", "after fitting, the page before the brands is open (0x512900)");
    check_brand_ends_and_removal(flow, c);

    // Seitenteil: Layout, Platz, Marke.
    unlock(c, 1, 2);
    press(flow, {MenuKey::Right, MenuKey::Right, MenuKey::Right, MenuKey::Right, MenuKey::Accept});
    check(package() == "MU_GarageDecals_Size.fng", "Seitenteil: Layout");
    press(flow, {MenuKey::Right, MenuKey::Accept});
    check(package() == "MU_GarageDecals_Slot.fng", "Layout 2: Platz");
    press(flow, {MenuKey::Right, MenuKey::Accept, MenuKey::Right, MenuKey::Accept, MenuKey::Accept});
    check(part_choice(c.garage().career, 100) != 0 && part_choice(c.garage().career, 24) != 0,
          "linkes Seitenteil, Platz 2");
    // Anderes Layout fragt und leert die Zone.
    check(package() == "MU_GarageDecals_Slot.fng", "a door or panel goes back to its places");
    press(flow, {MenuKey::Back, MenuKey::Left, MenuKey::Accept});
    check(flow.dialog() != nullptr, "anderes Layout: Rückfrage");
    press(flow, {MenuKey::Accept});
    check(part_choice(c.garage().career, 100) == 0 && package() == "MU_GarageDecals_Brand.fng",
          "Zone geleert, ein Platz: gleich die Marke");
}

// The colour belongs to the brand, not to the page (flag at +0xc of its entry, Speed.exe 1.4, 0x512900).
NFSU_TEST_DATA(garage_decal_colour_per_brand) {
    Data d = load(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&d.career);
    flow.update(3000);
    open_visual(flow, 4);
    press(flow, {MenuKey::Accept});  // windscreen
    check(std::string(flow.garage().package()) == "MU_GarageDecals_Brand.fng", "brands of the windscreen");
    auto on_car = [&]() { return part_choice(flow.shown_parts(), 67); };

    press(flow, {MenuKey::Right});
    const uint32_t first_white = on_car();
    press(flow, {MenuKey::Customize});
    const uint32_t first_black = on_car();
    check(first_white != 0 && first_black != 0 && first_white != first_black, "C changes the decal on the car");

    press(flow, {MenuKey::Right});
    const uint32_t second_white = on_car();
    check(decal_caption(flow) == "black", "the next brand is still white");
    press(flow, {MenuKey::Customize, MenuKey::Customize});
    check(on_car() == second_white && decal_caption(flow) == "black", "C twice: white again");

    press(flow, {MenuKey::Left});
    check(on_car() == first_black && decal_caption(flow) == "white", "the first brand is black again");
    press(flow, {MenuKey::Left});
    check(decal_caption(flow) == "none", "Remove Decal has no colour");
}

// Speed.exe 1.4: the page opens on the brand last chosen with Accept (0x73574c, read at 0x5122f1, written at 0x5129f8)
// and always with white (0x511bf0), also when its black decal is on the car.
NFSU_TEST_DATA(garage_decal_page_opens_white) {
    Data d = load(game_dir);
    Career& c = d.career;
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_visual(flow, 4);
    auto on_car = [&]() { return part_choice(flow.shown_parts(), 67); };
    auto installed = [&]() { return part_choice(c.garage().career, 67); };

    press(flow, {MenuKey::Accept, MenuKey::Right, MenuKey::Right});
    const uint32_t white = on_car();
    press(flow, {MenuKey::Customize});
    const uint32_t black = on_car();
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(black != white && installed() == black, "black decal installed");

    press(flow, {MenuKey::Accept});  // a yes left the page (NFS-6997)
    check(on_car() == white && decal_caption(flow) == "black", "opens on the same brand, in white");
    check(installed() == black, "the installed decal stays black");
    press(flow, {MenuKey::Back});
    check(on_car() == black, "leaving the page shows the installed decal");

    // Removing it does not change the brand the page opens on.
    press(flow, {MenuKey::Accept, MenuKey::Left, MenuKey::Left, MenuKey::Accept, MenuKey::Accept});
    check(installed() == 0, "decal removed");
    press(flow, {MenuKey::Accept});
    check(on_car() == white, "still the brand chosen last");
}

// Alle Symbole der neuen Seiten gibt es in FrontB.lzc.
NFSU_TEST_DATA(garage_livery_icons) {
    Data d = load(game_dir);
    Career& c = d.career;
    c.add_style_points(3000000);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    open_visual(flow, 3);
    if (flow.screen() != Screen::Garage) return;
    c.win_event(113, 1);  // alle Zonen und Bereiche frei
    std::set<uint32_t> shown;
    auto walk = [&](int count) {
        for (int i = 0; i < count; ++i) {
            collect_thumbs(flow.player(), shown);
            press(flow, {MenuKey::Right});
            flow.update(600);  // the row scrolls there in half a second
        }
        for (int i = 0; i < count; ++i) press(flow, {MenuKey::Left});  // the list does not go round
    };
    walk(6);                                                        // Lackmenü
    press(flow, {MenuKey::Back, MenuKey::Right, MenuKey::Accept});  // Zonen
    walk(7);
    for (int zone = 0; zone < 7; ++zone) {
        press(flow, {MenuKey::Accept});
        if (std::string(flow.garage().package()) == "MU_GarageDecals_Size.fng") {
            walk(2);
            for (int layout = 0; layout < 2; ++layout) {
                press(flow, {MenuKey::Accept});
                if (std::string(flow.garage().package()) == "MU_GarageDecals_Slot.fng") walk(8);
                press(flow, {MenuKey::Back, MenuKey::Right});
            }
        } else if (std::string(flow.garage().package()) == "MU_GarageDecals_Slot.fng") {
            walk(6);
        } else {
            walk(12);
        }
        press(flow, {MenuKey::Back, MenuKey::Right});
    }
    press(flow, {MenuKey::Back, MenuKey::Right, MenuKey::Accept, MenuKey::Accept});  // Vinyl, Ebene 1
    walk(5);
    press(flow, {MenuKey::Accept});
    walk(9);
    press(flow, {MenuKey::Back, MenuKey::Right, MenuKey::Accept});
    walk(5);
    std::set<uint32_t> textures;
    for (const TextureImage& t : load_texture_packs(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))))
        textures.insert(t.hash);
    std::string missing;
    int gone = 0;
    for (uint32_t h : shown)
        if (!textures.count(h)) {
            char text[12];
            std::snprintf(text, sizeof(text), " %08x", unsigned(h));
            missing += text;
            ++gone;
        }
    check(shown.size() > 60 && gone == 0,
          std::to_string(shown.size()) + " verschiedene Symbole, fehlen " + std::to_string(gone) + missing);
}
