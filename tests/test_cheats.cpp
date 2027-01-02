// Cheat codes: which text counts, where it is typed and what it opens (docs/frontend/autowahl.md, "Cheat codes").
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "frontend/menu_input.h"
#include "game/career.h"
#include "game/cheat_codes.h"
#include "game/livery_shop.h"
#include "game/parts_shop.h"
#include "game/race_simulation.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

template <class Reader>
void type(Reader& reader, const std::string& text) {
    for (const char c : text) reader.type(c);
}
void type(FrontEndFlow& flow, const std::string& text) {
    for (const char c : text) flow.type_char(c);
}

void press(FrontEndFlow& flow, std::initializer_list<MenuKey> keys) {
    for (const MenuKey k : keys) {
        flow.press(k);
        flow.update(16);
    }
}

Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

ChunkFile load_globalb(const std::string& game_dir) {
    return ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
}

// The menu with a career that has just begun: cars, tracks and parts are locked.
struct Menu {
    explicit Menu(const std::string& game_dir) : career(load_career(game_dir)), flow(FrontEndFlow::load(game_dir)) {
        career.new_game("MIATA", 1, 0);
        flow.set_career(&career);
        flow.update(3000);
    }
    Career career;
    FrontEndFlow flow;
};

void open_ride_list(FrontEndFlow& flow) {
    const int customize = find_named(flow.player(), "Customize");
    for (int i = 0; i < 8 && flow.player().focus() != customize; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::RideSelect, "CUSTOMIZE RIDE is open");
}

// Is this car in the open list? With a mark for a ready-made one: "SENTRA+".
bool listed(FrontEndFlow& flow, const std::string& car) {
    for (int i = 0; i < 40; ++i) press(flow, {MenuKey::Left});
    for (size_t last = size_t(-1); flow.car_choice() != last; press(flow, {MenuKey::Right})) {
        last = flow.car_choice();
        const bool own = flow.bar() && find_named(*flow.bar(), "Customize_text") >= 0 &&
                         flow.bar()->state(size_t(find_named(*flow.bar(), "Customize_text"))).visible;
        if (flow.car() + (own || flow.screen() != Screen::CarSelect ? "" : "+") == car) return true;
    }
    return false;
}

const ShopItem* level_2(const std::vector<ShopItem>& items) {
    const auto it = std::find_if(items.begin(), items.end(), [](const ShopItem& i) { return i.level == 2; });
    return it == items.end() ? nullptr : &*it;
}

// Keyboard of the menu input that only has characters.
struct Typist {
    std::string chars;
    static bool key_down(int) { return false; }
    static HWND handle() { return nullptr; }
    std::string take_chars() { return std::exchange(chars, {}); }
};

}  // namespace

NFSU_TEST(cheat_codes_every_kind) {
    CheatCodes codes;
    check(!codes.car(1) && !codes.performance_level(1) && !codes.visual_level(2) && !codes.track(1) &&
              !codes.ready_made_car(string_hash("NISMO_PRESET")) && !codes.drift_physics(),
          "nothing is open before a code");
    type(codes, "119focus");
    check(codes.car(1) && !codes.car(0), "a car: this one only");
    type(codes, "allmylvloneparts");
    check(codes.performance_level(1) && !codes.performance_level(2), "performance parts of level 1 only");
    type(codes, "allmylvl2parts");
    check(codes.performance_level(2) && !codes.performance_level(3), "performance parts of level 2");
    type(codes, "seemylvl2parts");
    check(codes.visual_level(2) && !codes.visual_level(1) && !codes.visual_level(3), "visual parts of level 2 only");
    type(codes, "givemenismo");
    check(codes.ready_made_car(string_hash("NISMO_PRESET")) && !codes.ready_made_car(string_hash("PETEY_PABLO")),
          "a ready-made car");
    type(codes, "slidingwithstyle");
    check(codes.drift_physics(), "drift physics");
    type(codes, "slidingwithstyle");
    check(!codes.drift_physics(), "the same code again switches them off");
    type(codes, "119focus");
    check(codes.car(1), "a second time keeps any other code on");
}

NFSU_TEST(cheat_codes_track_kinds) {
    constexpr uint32_t kCircuit = 1, kDrag = 2, kSprint = 4, kDrift = 8, kKnockout = 0x40, kFreeRun = 0x10;
    CheatCodes codes;
    type(codes, "gimmesomecircuits");
    check(codes.track(kCircuit | kKnockout | kFreeRun), "a circuit track, so also in lap knockout and free run");
    check(!codes.track(kSprint) && !codes.track(kDrag) && !codes.track(kDrift), "no other kind");
    type(codes, "gimmesomesprints");
    check(codes.track(kSprint) && !codes.track(kSprint | kDrift), "drift counts before sprint");
    type(codes, "driftdriftbaby");
    check(codes.track(kSprint | kDrift) && !codes.track(kDrag), "drift tracks");
    type(codes, "gimmesomedrag");
    check(codes.track(kDrag) && !codes.track(0), "drag tracks, no track without a kind");
}

NFSU_TEST(cheat_codes_matching) {
    CheatCodes codes;
    for (const char* wrong : {"119focu", "119FOCUS", "119 focus", "focus", "seemylvl1parts"}) type(codes, wrong);
    check(!codes.car(1) && !codes.visual_level(1), "wrong codes, among them one from guides that the program lacks");
    type(codes, std::string(50, 'x') + "119focus");
    check(codes.car(1), "what stood before the code does not matter");
    type(codes, "893n");
    codes.forget_typed();
    type(codes, "eon");
    check(!codes.car(3), "the beginning of a code is forgotten");
    check(!codes.type('8') && codes.type('\b') == std::nullopt, "a single character is no code");
}

NFSU_TEST_DATA(cheat_codes_cars_by_name) {
    const std::pair<const char*, const char*> cars[] = {
        {"119focus", "FOCUS"},   {"893neon", "NEON"},       {"899eclipse", "ECLIPSE"}, {"371impreza", "IMPREZA"},
        {"222lancer", "LANCER"}, {"922sentra", "SENTRA"},   {"667tiburon", "TIBURON"}, {"334mygolf", "GOLF"},
        {"77peugeot", "PEUGOT"}, {"777rx7", "RX7"},         {"350350z", "350Z"},       {"111skyline", "SKYLINE"},
        {"221miata", "MIATA"},   {"2000s2000", "S2000"},    {"889civic", "CIVIC"},     {"228supra", "SUPRA"},
        {"240240sx", "240SX"},   {"342integra", "INTEGRA"}, {"239celica", "CELICA"},   {"973rsx777", "RSX"}};
    const std::vector<CarTypeInfo> types = load_car_types(load_globalb(game_dir));
    for (const auto& [code, name] : cars) {
        CheatCodes codes;
        type(codes, code);
        std::string opened;
        for (const CarTypeInfo& t : types)
            if (codes.car(t.index)) opened += t.name;
        check(opened == name, std::string(code) + " opens " + name + ", got " + opened);
    }
}

NFSU_TEST_DATA(cheat_codes_car_lists) {
    Menu menu(game_dir);
    FrontEndFlow& flow = menu.flow;
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(flow.screen() == Screen::CarSelect && !listed(flow, "SKYLINE") && !listed(flow, "SENTRA+"),
          "locked without a code");
    press(flow, {MenuKey::Back, MenuKey::Back});
    type(flow, "111skyline");
    type(flow, "givemenismo");
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(listed(flow, "SKYLINE") && listed(flow, "SENTRA+") && !listed(flow, "350Z") && !listed(flow, "CIVIC+"),
          "quick race: the two cars of the codes, no others");
    press(flow, {MenuKey::Back, MenuKey::Back});
    open_ride_list(flow);
    check(listed(flow, "SKYLINE") && !listed(flow, "350Z"), "CUSTOMIZE RIDE has the Skyline as well");
}

NFSU_TEST_DATA(cheat_codes_not_for_the_first_career_car) {
    Career career = load_career(game_dir);
    career.begin_prolog();
    career.win_event(0, 1);
    type(career.cheats(), "111skyline");
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.open_underground_menu();
    flow.update(3000);
    check(flow.screen() == Screen::UgChooseCar && !listed(flow, "SKYLINE"), "the first career car is none of a code");
}

NFSU_TEST_DATA(cheat_codes_track_list) {
    const auto locked_tracks = [](FrontEndFlow& flow) {
        int locked = 0;
        for (size_t i = 0; i < flow.track_entries().size(); ++i) {
            const int o = find_named(flow.player(), "LockedIcon");
            locked += o >= 0 && flow.player().state(size_t(o)).visible;
            press(flow, {MenuKey::Right});
        }
        return locked;
    };
    Menu menu(game_dir);
    FrontEndFlow& flow = menu.flow;
    press(flow, {MenuKey::Accept, MenuKey::Accept, MenuKey::Accept});
    check(flow.screen() == Screen::TrackSelect && locked_tracks(flow) > 0, "circuit tracks are locked at first");
    press(flow, {MenuKey::Back, MenuKey::Back, MenuKey::Back});
    check(flow.screen() == Screen::MainMenu, "back in the main menu");
    type(flow, "gimmesomesprints");
    press(flow, {MenuKey::Accept, MenuKey::Accept, MenuKey::Accept});
    check(locked_tracks(flow) > 0, "the code for sprints does not open them");
    press(flow, {MenuKey::Back, MenuKey::Back, MenuKey::Back});
    type(flow, "gimmesomecircuits");
    press(flow, {MenuKey::Accept, MenuKey::Accept, MenuKey::Accept});
    check(flow.screen() == Screen::TrackSelect && locked_tracks(flow) == 0, "the code for circuits opens all");
}

NFSU_TEST_DATA(cheat_codes_performance_parts) {
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 0);
    check(c.check_upgrade(kEnginePath, 1) == Purchase::Locked, "the engine is locked at first");
    const bool entry_before = c.all_unlocked_upgrades_bought();
    type(c.cheats(), "allmylvloneparts");
    const float cash = c.cash();
    check(c.buy_upgrade(kEnginePath, 1) == Purchase::Bought && c.cash() < cash, "for sale, the career still pays");
    check(c.buy_upgrade(kEnginePath, 2) == Purchase::Locked, "level 2 stays locked");
    check(!c.upgrade_unlocked(kTurboPath, 1) && c.all_unlocked_upgrades_bought() == entry_before,
          "the rules of the career do not know the code: no tournament asks for these parts");

    Menu menu(game_dir);
    type(menu.flow, "allmylvloneparts");
    open_ride_list(menu.flow);
    press(menu.flow, {MenuKey::Accept});
    const GarageScreens& garage = menu.flow.garage();
    check(menu.flow.screen() == Screen::Garage && garage.offers_upgrade(kTurboPath, 1) &&
              !garage.offers_upgrade(kTurboPath, 2),
          "CUSTOMIZE RIDE lists level 1, not bought in the career");
}

NFSU_TEST_DATA(cheat_codes_visual_parts) {
    const ChunkFile globalb = load_globalb(game_dir);
    const CarPartDatabase parts = CarPartDatabase::load(globalb);
    const std::vector<CarTypeInfo> types = load_car_types(globalb);
    const auto miata = std::find_if(types.begin(), types.end(), [](const CarTypeInfo& t) { return t.name == "MIATA"; });
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 0);
    c.win_event(1, 1);
    constexpr bool kCareer = true, kCustomizeRide = false;
    PartsShop shop(parts, *miata, c, kCareer), ride(parts, *miata, c, kCustomizeRide);
    std::vector<ShopItem> front = shop.items(PartCategory::FrontBumper);
    check(level_2(front) && level_2(front)->locked && !level_2(ride.items(PartCategory::FrontBumper)) &&
              !shop.colour_level_open(2) && !ride.colour_level_open(2),
          "level 2 is locked in the career and missing in CUSTOMIZE RIDE");

    type(c.cheats(), "seemylvl2parts");
    front = shop.items(PartCategory::FrontBumper);
    check(level_2(front) && !level_2(front)->locked && level_2(front)->price > 0, "career: open, for its price");
    const std::vector<ShopItem> own = ride.items(PartCategory::FrontBumper);
    check(level_2(own) && !level_2(own)->locked && level_2(own)->price == 0, "CUSTOMIZE RIDE: there, for nothing");
    check(std::none_of(own.begin(), own.end(), [](const ShopItem& i) { return i.level == 3; }), "no part of level 3");
    check(shop.colour_level_open(2) && !shop.colour_level_bought(2) && ride.colour_level_open(2) &&
              !ride.colour_level_open(3),
          "paint of level 2: to buy in the career, free in CUSTOMIZE RIDE");
    const std::vector<StyleReward> rewards = load_style_rewards(globalb);
    const LiveryShop livery(shop, rewards);
    check(shop.area_offered(PaintArea::Muffler), "paint for the muffler");
    check(livery.zone_unlocked(DecalZone::LeftDoor) && !livery.zone_unlocked(DecalZone::Hood),
          "decals on the doors (level 2), not on the hood (level 3)");
}

NFSU_TEST_DATA(cheat_codes_only_in_the_main_menu) {
    Menu menu(game_dir);
    FrontEndFlow& flow = menu.flow;
    const CheatCodes& codes = menu.career.cheats();
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::ModeSelect, "the list of modes is open");
    type(flow, "111skyline");
    check(!codes.car(19), "it reads no codes");
    press(flow, {MenuKey::Back});
    type(flow, "111sky");
    press(flow, {MenuKey::Accept, MenuKey::Back});
    type(flow, "line");
    check(flow.screen() == Screen::MainMenu && !codes.car(19), "another screen ends a code half typed");

    Typist keys{"111skyline"};
    MenuInput input;
    type(flow, poll_front_end(input, keys, flow));
    check(codes.car(19), "typed on the keyboard of the main menu it counts");
}

NFSU_TEST_DATA(cheat_codes_are_not_saved) {
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 0);
    const std::string before = c.save();
    type(c.cheats(), "111skyline");
    type(c.cheats(), "allmylvl2parts");
    check(c.save() == before, "the save is the same with and without codes");
    Career next = load_career(game_dir);
    check(next.load(c.save()) && !next.cheats().car(19), "the next start of the program knows no code");
    check(c.load(before) && c.cheats().car(19), "another profile keeps the codes");
    c.reset();
    check(c.cheats().car(19) && c.cheats().performance_level(2), "and so does a new one");
}

NFSU_TEST_DATA(cheat_codes_drift_physics) {
    constexpr float kLeastShare = 0.5f;  // of the way without the code
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.opponent_cars = {"CIVIC"};
    check(drive_physics(setup) == DriveMode::Street, "off without the code");
    setup.drift_physics = true;
    setup.mode = DriveMode::Drag;
    check(drive_physics(setup) == DriveMode::Drag, "no effect in drag");
    setup.mode = DriveMode::Street;
    setup.autodrive = true;
    RaceSimulation sim(game_dir, setup);
    check(sim.racer(0).vehicle->mode() == DriveMode::Drift && sim.racer(1).vehicle->mode() == DriveMode::Drift,
          "every car of a circuit race drives as in drift");
    check(!sim.drift() && sim.racer_count() == 2, "but the race is none for drift points");

    setup.drift_physics = false;
    RaceSimulation street(game_dir, setup);
    for (int i = 0; i < 60 * 40; ++i) {
        sim.update(1.0f / 60.0f);
        street.update(1.0f / 60.0f);
    }
    for (size_t k = 0; k < 2; ++k) {
        const float drift_laps = sim.race().racer(k).progress, street_laps = street.race().racer(k).progress;
        check(drift_laps > kLeastShare * street_laps && drift_laps != street_laps,
              "computer driver " + std::to_string(k) + " gets along with it: " + std::to_string(drift_laps) +
                  " laps, otherwise " + std::to_string(street_laps));
    }
}
