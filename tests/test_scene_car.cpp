// The car in the tunnel behind the menus (frontend/scene_car.h): FE_SKYLINE before a car is chosen, then the last one.
#include <algorithm>
#include <initializer_list>
#include <string>
#include <vector>

#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/front_end_flow.h"
#include "frontend/scene_car.h"
#include "game/car_customization.h"
#include "game/career.h"
#include "game/profiles.h"
#include "scene/car_model.h"
#include "temp_folder.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;
using nfsu::test::TempFolder;

namespace {

Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

CarPreset fe_skyline(const std::string& game_dir) {
    const std::vector<CarPreset> presets =
        load_car_presets(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    const CarPreset* preset = find_car_preset(presets, string_hash("FE_SKYLINE"));
    check(preset != nullptr, "FrontB.lzc has FE_SKYLINE");
    return preset ? *preset : CarPreset{};
}

bool is_showroom(const SceneCar& car, const CarPreset& preset) {
    return car == SceneCar{preset.car, preset.parts};
}

// Steps through the menu as MenuMode does: the car of each screen is the last one of the next.
void press(FrontEndFlow& flow, SceneCar& car, std::initializer_list<MenuKey> keys) {
    for (const MenuKey key : keys) {
        flow.press(key);
        flow.update(16);
        car = scene_car(flow, car);
    }
}

}  // namespace

// Main menu 0x4b2c30: only the first visit of the program builds FE_SKYLINE, afterwards the last car stays, also in the
// new menu after a race.
NFSU_TEST_DATA(scene_car_first_and_later_main_menu) {
    const CarPreset preset = fe_skyline(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.update(3000);
    check(flow.screen() == Screen::MainMenu, "main menu");
    SceneCar car = scene_car(flow, SceneCar{});
    check(is_showroom(car, preset), "first visit: FE_SKYLINE with its parts and stock levels");
    press(flow, car, {MenuKey::Accept});
    check(flow.screen() == Screen::ModeSelect && is_showroom(car, preset), "it stays on a page without a car");

    press(flow, car, {MenuKey::Accept, MenuKey::Right});
    const SceneCar chosen = car;
    check(flow.screen() == Screen::CarSelect && chosen.name == flow.car(), "the car selection shows the chosen car");
    check(!is_showroom(chosen, preset), "which is another one: " + chosen.name);
    press(flow, car, {MenuKey::Back, MenuKey::Back});
    check(flow.screen() == Screen::MainMenu && car == chosen, "later visit: the chosen car stays");

    const FrontEndFlow after_race = FrontEndFlow::load(game_dir);
    check(after_race.screen() == Screen::MainMenu && scene_car(after_race, chosen) == chosen,
          "the menu after a race goes on with it");
}

// Profile page 0x417700: FE_SKYLINE on every visit, and the main menu behind it keeps it.
NFSU_TEST_DATA(scene_car_profile_page) {
    const CarPreset preset = fe_skyline(game_dir);
    const TempFolder folder("nfsu_test_scene_car");
    Career career = load_career(game_dir);
    Profiles profiles(folder.path());
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.set_profiles(&profiles);
    flow.update(3000);
    check(flow.screen() == Screen::Profile, "profile page");
    check(is_showroom(scene_car(flow, {}), preset), "first visit");
    check(is_showroom(scene_car(flow, SceneCar{"GOLF", {}}), preset), "after another car, for example after a log out");
    SceneCar car = scene_car(flow, {});
    press(flow, car, {MenuKey::Back});
    check(is_showroom(car, preset), "behind the page that follows");
}

// DUMMY_SKIN1 and DUMMY_WHEEL1 are where the original mixes the paint and the rim colour of this car, so neither may
// show as it lies in the file. The preset names a rim colour no part has: the original then mixes with white
// (0x5aa880), the rim keeps its texture.
NFSU_TEST_DATA(scene_car_fe_skyline_paint) {
    const CarPreset preset = fe_skyline(game_dir);
    const CarCatalog catalog(game_dir);
    CarOptions options;
    options.parts = preset.parts;
    const CarAssembly car = assemble_car(catalog, preset.car, options);
    check(car.problems.empty(), "assembled without problems");
    const auto skin = std::find_if(car.textures.begin(), car.textures.end(), [](const TextureImage& t) {
        return t.name.find("SKYLINE_SKIN1_METAL_L3_TEST04") == 0;
    });
    check(skin != car.textures.end(), "the paint and the vinyl are mixed into a skin");
    if (skin == car.textures.end()) return;

    const uint32_t rim_colour = part_choice(preset.parts, uint8_t(CarSlot::PaintRim));
    const std::vector<CarPart>& parts = catalog.parts().parts();
    check(rim_colour != 0 &&
              std::none_of(parts.begin(), parts.end(), [&](const CarPart& p) { return p.part_hash == rim_colour; }),
          "no part has the rim colour of the preset");
    const CarPart* wheel = nullptr;
    for (const CarPart& p : parts)
        if (p.part_hash == part_choice(preset.parts, uint8_t(CarSlot::Wheel))) wheel = &p;
    check(wheel != nullptr, "the rim is in the part database");
    if (!wheel) return;
    const uint32_t rim_texture = string_hash("_WHEEL", wheel->attribute_or(car_attr::TextureName, 0));

    bool painted = false, rims = false, raw = false;
    for (const CarPiece& piece : car.pieces)
        for (const SurfaceLook& look : piece.looks) {
            painted = painted || look.texture == skin->hash;
            rims = rims || (piece.slot == CarSlot::Wheel && look.texture == rim_texture);
            raw = raw || look.texture == string_hash("DUMMY_SKIN1") || look.texture == string_hash("DUMMY_WHEEL1");
        }
    check(painted && rims && !raw, "body in that skin, rims in their own texture, no raw buffer texture");
}
