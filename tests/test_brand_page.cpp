// The brands of the performance shop: reader of the packages (assets/part_packages.h), the page between level and
// purchase (frontend/brand_page.h) and the brand of the turbo in the career, which picks its sound.
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/part_packages.h"
#include "audio/game_sounds.h"
#include "autopilot/menu_pilot.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_renderer.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

constexpr int kEnginePath = 2;

Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

// A career far enough on to have the first levels unlocked and money for them.
Career rich_career(const std::string& game_dir) {
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 0);
    for (uint32_t id = 1; id <= 60; ++id)
        if (c.event(id)) c.start_event(id), c.win_event(id, 1);
    return c;
}

std::string text(const PackagePlayer& page, const LanguageTable& language, const char* name) {
    const int o = find_named(page, name);
    if (o < 0) return {};
    const std::u16string s = object_text(page.package().objects[size_t(o)], page.state(size_t(o)), &language);
    return std::string(s.begin(), s.end());
}

void press(FrontEndFlow& flow, const std::vector<MenuKey>& keys) {
    for (const MenuKey key : keys) {
        flow.press(key);
        flow.update(500);
    }
}

// From the hub into the performance shop, on the given path.
void open_shop(FrontEndFlow& flow, int path) {
    flow.open_career_garage();
    press(flow, {MenuKey::Right, MenuKey::Accept});
    for (int i = 0; i < 9 && flow.career_screens().shop().path() != path; ++i) press(flow, {MenuKey::Down});
}

std::string turbo_bank(const Career& c) {
    audio::RaceCarSound car;
    car.turbo_level = c.levels()[kTurboPath];
    car.turbo_brand = audio::fitted_turbo_brand(car.turbo_level, c.turbo_brand());
    const std::string path = audio::race_sound_paths("game", car)[static_cast<size_t>(audio::Bank::Turbo)];
    return path.substr(path.find("TURBO_"));
}

}  // namespace

NFSU_TEST_DATA(part_packages) {
    const std::vector<PartPackage> all =
        load_part_packages(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    for (int level = 1; level <= kUpgradeLevels; ++level) {
        std::vector<uint8_t> brands;
        int number = 0;
        for (const PartPackage& p : packages_for(all, kTurboPath, level)) {
            ++number;
            check(p.number == number && p.brands.size() == 1, "turbo package " + std::to_string(number));
            brands.insert(brands.end(), p.brands.begin(), p.brands.end());
        }
        check(brands == std::vector<uint8_t>{22, 20, 46, 6, 50}, "brands of turbo level " + std::to_string(level));
        for (int path = 0; path < kUpgradePaths; ++path)
            check(!packages_for(all, path, level).empty(), "packages for path " + std::to_string(path));
    }
    check(packages_for(all, kTurboPath, 0).empty(), "stock has none");
}

NFSU_TEST_DATA(career_turbo_brand) {
    Career c = rich_career(game_dir);
    check(turbo_bank(c) == "TURBO_00_MB.abk", "no turbo: plain bank");
    check(c.buy_upgrade(kTurboPath, 1, 20) == Purchase::Bought && turbo_bank(c) == "TURBO_00A_MB.abk", "brand 20");

    Career loaded = load_career(game_dir);
    check(loaded.load(c.save()) && loaded.turbo_brand() == 20 && turbo_bank(loaded) == "TURBO_00A_MB.abk",
          "the save keeps the brand");
    check(c.buy_upgrade(kEnginePath, 1, 7) == Purchase::Bought && c.turbo_brand() == 20, "an engine has no say in it");
    const float cash = c.cash();
    check(c.buy_upgrade(kTurboPath, 1, 46) == Purchase::Installed && c.cash() == cash && c.turbo_brand() == 46,
          "a bought level again with another brand");

    // A turbo without a brand writes no line, as in saves from before the brand page.
    Career old = rich_career(game_dir);
    old.buy_upgrade(kTurboPath, 1);
    check(old.save().find("turbobrand") == std::string::npos && loaded.load(old.save()) && loaded.turbo_brand() == 0 &&
              turbo_bank(loaded) == "TURBO_00B_MB.abk",
          "an old save loads and sounds like the first brand");
    c.begin_prolog();
    check(c.turbo_brand() == 0, "a new career forgets it");
}

NFSU_TEST_DATA(brand_page) {
    Career c = rich_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    open_shop(flow, kTurboPath);
    check(flow.screen() == Screen::UgShop && flow.career_screens().shop().path() == kTurboPath, "shop on the turbo");
    const float cash = c.cash();
    press(flow, {MenuKey::Right, MenuKey::Accept});
    check(flow.screen() == Screen::UgBrand && c.cash() == cash, "a level leads to its brands");
    const auto shown = [&](const char* name) { return text(flow.player(), flow.language(), name); };
    check(shown("PerformanceHeading") == "Brand Package 1" && shown("UpgradeBlurb").find("HKS USA") == 0,
          "HKS comes first: " + shown("PerformanceHeading") + ", " + shown("UpgradeBlurb"));
    press(flow, {MenuKey::Right});
    check(shown("PerformanceHeading") == "Brand Package 2" && shown("UpgradeBlurb").find("GReddy") == 0, "then GReddy");
    press(flow, {MenuKey::Right, MenuKey::Right, MenuKey::Right, MenuKey::Right});
    check(shown("PerformanceHeading") == "Brand Package 5", "the list ends after five");
    press(flow, {MenuKey::Left, MenuKey::Left, MenuKey::Left, MenuKey::Left, MenuKey::Left});
    check(shown("PerformanceHeading") == "Brand Package 1", "and does not wrap");
    press(flow, {MenuKey::Right});

    press(flow, {MenuKey::Accept});
    check(flow.asking() && flow.dialog() && text(*flow.dialog(), flow.language(), "message_blurb") == "Buy this part?",
          "asks before it buys");
    press(flow, {MenuKey::Right, MenuKey::Accept});
    check(flow.screen() == Screen::UgBrand && !flow.asking() && c.cash() == cash, "Cancel buys nothing");
    press(flow, {MenuKey::Accept, MenuKey::Accept});
    check(flow.screen() == Screen::UgShop && c.levels()[kTurboPath] == 1 && c.turbo_brand() == 20 &&
              c.cash() == cash - float(c.upgrade_price(kTurboPath, 1)),
          "OK buys the turbo of GReddy");
    const CareerShop& shop = flow.career_screens().shop();
    check(shop.path() == kTurboPath && shop.level() == 1, "the shop stands where it was");

    // Installed: nothing to choose. Taken off and fitted again: brands again, for free.
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::UgShop && flow.dialog() && c.turbo_brand() == 20, "installed already");
    press(flow, {MenuKey::Accept});  // closes the message
    press(flow, {MenuKey::Left, MenuKey::Accept, MenuKey::Accept, MenuKey::Right, MenuKey::Accept});
    check(flow.screen() == Screen::UgBrand && c.levels()[kTurboPath] == 0, "an owned level shows the brands too");
    press(flow, {MenuKey::Accept});
    check(flow.dialog() && text(*flow.dialog(), flow.language(), "message_blurb") == "Install this part now?",
          "asks before it installs");
    press(flow, {MenuKey::Accept});
    check(c.levels()[kTurboPath] == 1 && c.turbo_brand() == 22, "fitted with the first brand");

    press(flow, {MenuKey::Right, MenuKey::Accept});
    check(flow.screen() == Screen::UgBrand, "level 2");
    press(flow, {MenuKey::Back});
    check(flow.screen() == Screen::UgShop && shop.path() == kTurboPath && shop.level() == 2, "Back keeps the level");
    press(flow, {MenuKey::Back});
    check(flow.screen() == Screen::Garage && flow.take_save_request(), "the purchase is saved on leaving");
}

NFSU_TEST_DATA(brand_page_autopilot) {
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 0);
    for (uint32_t id = 1; id <= 6; ++id) c.start_event(id), c.win_event(id, 1);
    check(!c.all_unlocked_upgrades_bought(), "parts are missing");
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    open_shop(flow, kEnginePath);
    autopilot::MenuPilot pilot;
    for (int i = 0; i < 200 && flow.screen() != Screen::Garage; ++i) {
        const autopilot::MenuStep step = pilot.step(flow, c);
        if (step.key) flow.press(*step.key);
        flow.update(500);
    }
    check(c.all_unlocked_upgrades_bought() && flow.screen() == Screen::Garage,
          "the autopilot buys them all and leaves");
}
