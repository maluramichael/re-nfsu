// The lists of cars in the menus: their order, the bar with the arrows, style points and reputation below the car.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "assets/style_rewards.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "frontend/menu_car.h"
#include "game/career.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

using Screen = FrontEndFlow::Screen;

void press(FrontEndFlow& flow, std::initializer_list<MenuKey> keys) {
    for (const MenuKey k : keys) {
        flow.press(k);
        flow.update(16);
    }
}

bool shown(const PackagePlayer* page, const char* name) {
    const int o = page ? find_named(*page, name) : -1;
    return o >= 0 && page->state(size_t(o)).visible;
}

bool has_bar(const FrontEndFlow& flow) {
    return shown(flow.middle(), "Select_arrow_left") && shown(flow.middle(), "Select_arrow_right") &&
           !shown(flow.middle(), "UpgradeLevelIcon");
}

// Colour of an object as 0xRRGGBB, -1 when it is not shown.
int colour(const PackagePlayer* page, const char* name) {
    if (!shown(page, name)) return -1;
    const ObjectData& d = page->state(size_t(find_named(*page, name))).data;
    return d.i(data_offset::Color + 2) << 16 | d.i(data_offset::Color + 1) << 8 | d.i(data_offset::Color);
}
float width(const PackagePlayer* page, const char* name) {
    return shown(page, name) ? page->state(size_t(find_named(*page, name))).data.f(data_offset::Size) : 0;
}
constexpr int kLit = 0xb7bf00, kDark = 0x0080c0;  // DisplayReputation 0x4b0fd0

std::u16string style_text(const FrontEndFlow& flow) {
    if (!shown(flow.background(), "Style_P1")) return {};
    return flow.background()->state(size_t(find_named(*flow.background(), "Style_P1"))).text;
}

bool ends_with(const std::u16string& text, const std::u16string& end) {
    return text.size() > end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

// Bodywork of level 3 in every slot that counts for the reputation: more than one star.
CarPartChoices tuned_parts(const std::string& game_dir) {
    const CarPartDatabase db = CarPartDatabase::load(ChunkFile::load(path_join(game_dir, "GLOBAL/GLOBALB.LZC")));
    CarPartChoices choices;
    for (const uint8_t slot : {uint8_t(8), uint8_t(11), uint8_t(17)})
        for (const CarPart& p : db.parts())
            if (p.slot == slot && p.level == 3) {
                set_part_choice(choices, slot, p.part_hash);
                break;
            }
    return choices;
}

}  // namespace

NFSU_TEST(car_list_order_rule) {
    const auto car = [](const char* name, uint16_t group, float rating) {
        MenuCar c;
        c.name = name;
        c.unlock_group = group;
        c.rating = rating;
        return c;
    };
    std::vector<MenuCar> cars = {car("SLOW_LOCKED", 4, 1), car("FAST", 0, 9), car("B", 0, 5), car("A", 0, 5),
                                 car("SLOW", 0, 2)};
    sort_menu_cars(cars);
    std::string order;
    for (const MenuCar& c : cars) order += c.name + " ";
    check(order == "SLOW A B FAST SLOW_LOCKED ", "never locked first, then rating, then name: " + order);
}

// The start of the list as footage of the PC version shows it, and the strongest car at its end.
NFSU_TEST_DATA(car_list_order) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.update(3000);
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(flow.screen() == Screen::CarSelect, "car selection open");
    std::vector<std::string> cars = {flow.car()};
    for (press(flow, {MenuKey::Right}); flow.car() != cars.back() && cars.size() < 100; press(flow, {MenuKey::Right}))
        cars.push_back(flow.car());
    const std::vector<std::string> first = {"GOLF",    "CIVIC",  "PEUGOT", "MIATA",  "NEON",
                                            "ECLIPSE", "CELICA", "RX7",    "LANCER", "FOCUS"};
    std::string order;
    for (const std::string& c : cars) order += c + " ";
    check(cars.size() == 20 && std::equal(first.begin(), first.end(), cars.begin()) && cars.back() == "SKYLINE",
          "order of the list: " + order);
}

NFSU_TEST_DATA(car_select_bar_style_reputation) {
    Career career = load_career(game_dir);
    career.add_style_points(12345);
    career.garage().rides["CIVIC"] = tuned_parts(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.update(3000);
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(flow.screen() == Screen::CarSelect && has_bar(flow), "SELECT CAR: bar with both arrows, no upgrade mark");
    check(ends_with(style_text(flow), u" 12345"), "style points of the profile");
    // The gloss paint of the factory gives 30 points: the first field towards the first star.
    check(colour(flow.background(), "rep_star_1") == kDark && colour(flow.background(), "RepFillMeter_bar00") == kLit &&
              colour(flow.background(), "RepFillMeter_bar01") == kDark,
          "car without parts: no star, one field");
    check(shown(flow.background(), "INCOMING_TEXT") && colour(flow.background(), "Rep_X1") == kDark,
          "word and factors above the stars");
    press(flow, {MenuKey::Right});
    check(flow.car() == "CIVIC" && colour(flow.background(), "rep_star_1") == kLit &&
              colour(flow.background(), "rep_star_5") == kDark,
          "the tuned car has a star");
    // 32 x 32 picture: the highest star reached with 0.9 times its size, the others with 0.75.
    float largest = 0;
    int large = 0;
    for (const char* n : {"rep_star_1", "rep_star_2", "rep_star_3", "rep_star_4", "rep_star_5"}) {
        const float w = width(flow.background(), n);
        largest = std::max(largest, w);
        large += w > 24.5f;
    }
    check(std::fabs(largest - 28.8f) < 0.01f && large == 1, "one star is larger");
}

NFSU_TEST_DATA(customize_ride_bar_style_reputation) {
    Career career = load_career(game_dir);
    career.add_style_points(700);
    career.garage().rides["GOLF"] = tuned_parts(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.update(3000);
    const int customize = find_named(flow.player(), "Customize");
    for (int i = 0; i < 8 && flow.player().focus() != customize; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::RideSelect && has_bar(flow), "CUSTOMIZE RIDE: bar with both arrows");
    check(ends_with(style_text(flow), u" 700") && colour(flow.background(), "rep_star_1") == kLit, "style and star");
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::Garage && ends_with(style_text(flow), u" 700") &&
              colour(flow.background(), "rep_star_1") == kLit,
          "and in its garage, outside a career");
}

namespace {

// Entries of the open list from its first one on, as "CAR" or "CAR+" when it cannot be customized.
std::vector<std::string> walk_list(FrontEndFlow& flow) {
    for (int i = 0; i < 40; ++i) press(flow, {MenuKey::Left});
    std::vector<std::string> out;
    for (size_t last = size_t(-1); flow.car_choice() != last; press(flow, {MenuKey::Right})) {
        last = flow.car_choice();
        out.push_back(flow.car() + (flow.bar() && shown(flow.bar(), "Customize_text") ? "" : "+"));
    }
    return out;
}

std::string joined(const std::vector<std::string>& cars) {
    std::string out;
    for (const std::string& c : cars) out += c + " ";
    return out;
}

std::vector<std::string> behind_the_sorted(const std::vector<std::string>& cars) {
    return {cars.begin() + std::min<std::ptrdiff_t>(20, std::ptrdiff_t(cars.size())), cars.end()};
}

const CarPreset& preset(const std::vector<CarPreset>& presets, const char* key) {
    const CarPreset* p = find_car_preset(presets, string_hash(key));
    if (!p) throw std::runtime_error(std::string("no preset ") + key);
    return *p;
}

}  // namespace

// The preset gives car and parts, the reward the points; rewards of another kind and unknown presets add nothing.
NFSU_TEST(ready_made_cars_rule) {
    MenuCar golf;
    golf.name = "GOLF";
    golf.maker = "VOLKSWAGEN";
    const std::vector<CarPreset> presets = {{"GOLF", "TUNED", 11, {{uint8_t(8), 77u}}},
                                            {"MISSING", "NO_CAR", 12, {}},
                                            {"GOLF", "ONLINE_NEON", string_hash("ONLINE_NEON"), {}}};
    const std::vector<StyleReward> rewards = {{100, StyleRewardKind::Vinyl, 11},
                                              {200, StyleRewardKind::SponsorCar, 11},
                                              {300, StyleRewardKind::SponsorCar, 12},
                                              {400, StyleRewardKind::SponsorCar, 13}};
    const std::vector<MenuCar> cars = ready_made_cars({golf}, presets, rewards);
    check(cars.size() == 2, "one reward with a car, one car for online races");
    check(cars[0].kind == MenuCarKind::ReadyMade && cars[0].style_points == 200 && cars[0].maker == "VOLKSWAGEN" &&
              part_choice(cars[0].parts, 8) == 77,
          "car, points and parts of the reward");
    check(cars[1].kind == MenuCarKind::Online, "the car for online races comes after them");
}

NFSU_TEST_DATA(car_list_ready_made_cars) {
    const std::vector<CarPreset> presets =
        load_car_presets(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    Career career = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.update(3000);
    career.add_style_points(45999);
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    std::vector<std::string> cars = walk_list(flow);
    check(cars.size() == 20 && cars.back() == "SKYLINE", "one point below the first car: " + joined(cars));

    career.add_style_points(1);
    press(flow, {MenuKey::Back, MenuKey::Accept});
    cars = walk_list(flow);
    check(joined(behind_the_sorted(cars)) == "INTEGRA+ ", "the Vortex car at 46000 points: " + joined(cars));
    check(flow.shown_parts() == preset(presets, "XMOD_PRESET").parts, "with the parts of its preset");
    check(colour(flow.background(), "rep_star_1") == kLit, "and their reputation");
    press(flow, {MenuKey::Customize});
    check(flow.screen() == Screen::CarSelect, "it cannot be customized");

    career.add_style_points(3000000);
    press(flow, {MenuKey::Back, MenuKey::Accept});
    cars = walk_list(flow);
    check(joined(behind_the_sorted(cars)) ==
              "SENTRA+ INTEGRA+ ECLIPSE+ SKYLINE+ 350Z+ CIVIC+ CIVIC+ 350Z+ CELICA+ SKYLINE+ ",
          "all ready-made cars in the order of the rewards: " + joined(cars));

    press(flow, {MenuKey::Accept});
    for (int i = 0; i < 4 && flow.screen() != Screen::MainMenu; ++i) press(flow, {MenuKey::Accept});
    const std::optional<RaceRequest> race = flow.take_race_request();
    check(race && race->car == "SKYLINE" && race->parts == preset(presets, "LOSTPRO_PRESET").parts &&
              race->upgrades.level == std::array<int, 11>{},
          "race in the last one with its look and the engine of the factory");
}

NFSU_TEST_DATA(car_list_career_car) {
    Career career = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.update(3000);
    career.new_game("GOLF", 1, 0);
    career.garage().career = tuned_parts(game_dir);
    career.garage().rides["GOLF"] = {{uint8_t(30), 5u}};
    career.install_all_upgrades();
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    const std::vector<std::string> cars = walk_list(flow);
    check(cars.size() > 1 && cars.back() == "GOLF+" && cars.front() == "GOLF", "career car last: " + joined(cars));
    check(flow.shown_parts() == career.garage().career && colour(flow.background(), "rep_star_1") == kLit,
          "with the look it has in the career");
    for (int i = 0; i < 4 && flow.screen() != Screen::MainMenu; ++i) press(flow, {MenuKey::Accept});
    const std::optional<RaceRequest> race = flow.take_race_request();
    check(race && race->car == "GOLF" && race->parts == career.garage().career &&
              race->upgrades.level == career.levels() && race->upgrades.junkman == career.junkman(),
          "race with its look and its performance parts");
}

// CUSTOMIZE RIDE has only the player's own cars, the selection for online races three more at the front.
NFSU_TEST_DATA(car_list_other_screens) {
    Career career = load_career(game_dir);
    career.add_style_points(3000000);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.update(3000);
    const int customize = find_named(flow.player(), "Customize");
    for (int i = 0; i < 8 && flow.player().focus() != customize; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::RideSelect && walk_list(flow).size() == 20, "CUSTOMIZE RIDE: 20 cars");

    press(flow, {MenuKey::Back});
    const int online = find_named(flow.player(), "Online");
    for (int i = 0; i < 8 && flow.player().focus() != online; ++i) press(flow, {MenuKey::Down});
    press(flow, {MenuKey::Accept, MenuKey::Up, MenuKey::Up, MenuKey::Accept});
    check(flow.screen() == Screen::CarSelect, "SELECT CAR of PLAY ONLINE");
    const std::vector<std::string> cars = walk_list(flow);
    check(cars.size() == 33 && cars[0] == "CELICA+" && cars[1] == "NEON+" && cars[2] == "RX7+" && cars[3] == "GOLF",
          "three cars for online races first: " + joined(cars));
    for (int i = 0; i < 40; ++i) press(flow, {MenuKey::Left});
    check(flow.ride_upgrades().level[2] == 2 && !flow.ride_parts().empty(), "with level 2 parts and their look");
}

// The row, the logo, the maker, the plate and the texts of the race name the same car. INTEGRA, TIBURON and MIATA have
// other names in other regions (0x4c2a50, 0x4c2b00, 0x4c6970), none of them may be mixed in.
NFSU_TEST_DATA(car_names_agree) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career c = load_career(game_dir);
    c.win_event(113, 1);
    flow.set_career(&c);
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    std::map<std::string, std::string> expected = {
        {"INTEGRA", "ACURA INTEGRA"}, {"TIBURON", "HYUNDAI TIBURON"}, {"MIATA", "MAZDA MIATA"}};
    const auto ascii = [](const std::u16string& text) {
        std::string out;
        for (const char16_t letter : text) out += char(std::toupper(int(letter)));
        return out;
    };
    const auto upper = [&](uint32_t label) { return ascii(language_text(flow.language(), label, u"?")); };
    for (int i = 0; i < 60 && !expected.empty(); ++i, press(flow, {MenuKey::Right})) {
        const auto want = expected.find(flow.car());
        if (want == expected.end()) continue;
        const auto& [name, plate] = *want;
        const PackagePlayer& page = flow.player();
        const ObjectState& logo = page.state(size_t(find_named(page, "SecondaryCarLogo")));
        const std::string maker = upper(page.state(size_t(find_named(page, "SelectCar"))).label_hash);
        const std::string shown =
            ascii(flow.background()->state(size_t(find_named(*flow.background(), "PlayerName_P1"))).text);
        check(logo.texture_hash == feng_hash("SECONDARY_LOGO_" + name), "logo of " + name);
        check(shown == plate && maker + " " + upper(car_model_label(name)) == plate,
              plate + ": " + shown + ", " + maker);
        expected.erase(want);
    }
    check(expected.empty(), "all three cars are in the list");
}
