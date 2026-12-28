// The lists of cars in the menus: their order, the bar with the arrows, style points and reputation below the car.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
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
