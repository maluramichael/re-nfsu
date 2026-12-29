// The performance shop sells the levels one after the other and says why it refuses one (Speed.exe 1.4, 0x50b2d0,
// 0x50aac0). Needs game data for prices, unlocks and texts.
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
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
constexpr const char* kInstalled = "That part is already installed.";
constexpr const char* kNoMoney = "Your bankroll is too low to buy this part";
constexpr const char* kNeedsLevel1 = "You must install level 1 upgrade before^installing level 2 upgrade.";
constexpr const char* kNeedsLevel2 = "You must install level 2 upgrade before^installing level 3 upgrade.";

Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

// Every event won: all levels are free, and there is money for them.
Career rich_career(const std::string& game_dir) {
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 0);
    for (uint32_t id = 1; id <= 111; ++id)
        if (c.event(id)) c.start_event(id), c.win_event(id, 1);
    return c;
}

// The saved state with one line changed, as an older version or a player with less money would have it.
Career with_line(const std::string& game_dir, const Career& from, const std::string& key, const std::string& value) {
    std::string text = from.save();
    const size_t at = text.find("\n" + key + " ") + 1;
    check(at != 0, "the save has a line " + key);
    text.replace(at, text.find('\n', at) - at, key + " " + value);
    text.erase(text.rfind("sum "));
    uint32_t h = 2166136261u;
    for (const unsigned char ch : text) h = (h ^ ch) * 16777619u;
    char sum[16];
    std::snprintf(sum, sizeof(sum), "sum %08x\n", h);
    Career c = load_career(game_dir);
    check(c.load(text + sum), "the changed save loads");
    return c;
}

struct Shop {
    Shop(const std::string& game_dir, Career& career) : flow(FrontEndFlow::load(game_dir, "English")) {
        flow.set_career(&career);
        flow.open_career_garage();
        press({MenuKey::Right, MenuKey::Accept});
        for (int i = 0; i < kUpgradePaths && shop().path() != kEnginePath; ++i) press({MenuKey::Down});
        check(flow.screen() == Screen::UgShop && shop().path() == kEnginePath, "the shop is on the engine");
    }
    const CareerShop& shop() const { return flow.career_screens().shop(); }
    void press(const std::vector<MenuKey>& keys) {
        for (const MenuKey key : keys) {
            flow.press(key);
            flow.update(500);
        }
    }
    void look_at(int level) {
        for (int i = 0; i < kUpgradeLevels && shop().level() != level; ++i)
            press({shop().level() < level ? MenuKey::Right : MenuKey::Left});
    }
    // Text of the open window, empty without one.
    std::string message() const {
        if (!flow.dialog()) return {};
        const PackagePlayer& page = *flow.dialog();
        const int o = find_named(page, "message_blurb");
        const std::u16string s =
            object_text(page.package().objects[size_t(o)], page.state(size_t(o)), &flow.language());
        return std::string(s.begin(), s.end());
    }
    // Accept on a level; the message it answers with is closed again.
    std::string refused(int level) {
        look_at(level);
        press({MenuKey::Accept});
        const std::string text = message();
        check(flow.screen() == Screen::UgShop && !flow.asking(), "no page and no question for a refused level");
        if (!text.empty()) press({MenuKey::Accept});
        check(!flow.dialog() && shop().level() == level, "OK closes the message, the level stays");
        return text;
    }
    void take(int level) {
        look_at(level);
        press({MenuKey::Accept, MenuKey::Accept, MenuKey::Accept});  // level, first brand, OK
        check(flow.screen() == Screen::UgShop && !flow.dialog(), "back in the shop");
    }

    FrontEndFlow flow;
};

}  // namespace

NFSU_TEST_DATA(shop_level_order) {
    Career c = rich_career(game_dir);
    const float cash = c.cash();
    check(c.buy_upgrade(kEnginePath, 2) == Purchase::LevelMissing &&
              c.buy_upgrade(kEnginePath, 3) == Purchase::LevelMissing && c.cash() == cash &&
              c.levels()[kEnginePath] == 0 && !c.upgrade_bought(kEnginePath, 2),
          "level 2 and 3 without level 1 cost nothing and are not there");
    check(c.buy_upgrade(kEnginePath, 1) == Purchase::Bought && c.buy_upgrade(kEnginePath, 2) == Purchase::Bought,
          "one after the other");
    // The installed level counts, not the owned one.
    c.buy_upgrade(kEnginePath, 0);
    check(c.check_upgrade(kEnginePath, 3) == Purchase::LevelMissing, "level 2 is owned but taken off");
    const float left = c.cash();
    check(c.buy_upgrade(kEnginePath, 2) == Purchase::Installed && c.levels()[kEnginePath] == 2 && c.cash() == left,
          "an owned level 2 goes onto a stock car");
    c.buy_upgrade(kEnginePath, 0);
    c.buy_unlocked_upgrades();
    check(c.all_unlocked_upgrades_bought() && c.levels()[kEnginePath] == 3, "buying all fits the owned level first");
}

NFSU_TEST_DATA(shop_level_messages) {
    Career c = rich_career(game_dir);
    Shop shop(game_dir, c);
    const float cash = c.cash();
    check(shop.refused(0) == kInstalled, "stock on a stock car");
    check(shop.refused(2) == kNeedsLevel1, "level 2 needs level 1");
    check(shop.refused(3) == kNeedsLevel2, "level 3 needs level 2");
    check(c.cash() == cash && c.levels()[kEnginePath] == 0, "a refusal costs nothing");
    shop.take(1);
    shop.take(2);
    check(c.levels()[kEnginePath] == 2, "level 2 after level 1");
    check(shop.refused(2) == kInstalled, "installed already");

    shop.look_at(0);
    shop.press({MenuKey::Accept});
    check(shop.flow.asking() && shop.message() == "Install this part now?", "stock asks first");
    shop.press({MenuKey::Back});
    check(c.levels()[kEnginePath] == 2 && shop.shop().level() == 0, "Back leaves the car as it is");
    shop.press({MenuKey::Accept, MenuKey::Accept});
    check(c.levels()[kEnginePath] == 0 && shop.shop().path() == kEnginePath, "OK fits stock, the shop stays there");
    const float before = c.cash();
    shop.take(2);
    check(c.levels()[kEnginePath] == 2 && c.cash() == before, "an owned level 2 onto stock, for free");
}

NFSU_TEST_DATA(shop_level_no_money) {
    Career poor = with_line(game_dir, rich_career(game_dir), "cash", "100");
    Shop shop(game_dir, poor);
    check(shop.refused(1) == kNoMoney && shop.refused(2) == kNoMoney, "the money comes before the level below");
    check(poor.cash() == 100.0f, "and nothing is paid");

    Career fresh = load_career(game_dir);
    fresh.new_game("MIATA", 1, 0);
    Shop closed(game_dir, fresh);
    check(closed.refused(1).empty(), "a locked level says nothing");
}

// A save from the time when levels could be skipped: level 3 of the engine without 1 and 2.
NFSU_TEST_DATA(shop_level_old_save) {
    const Career c = rich_career(game_dir);
    const std::string save = c.save();
    const auto line = [&](const std::string& key) {
        const size_t at = save.find("\n" + key + " ") + 2 + key.size();
        return save.substr(at, save.find('\n', at) - at);
    };
    std::string levels = line("levels"), bought = line("bought");
    levels[kEnginePath] = '3';
    bought[kEnginePath] = '4';
    Career old = with_line(game_dir, with_line(game_dir, c, "levels", levels), "bought", bought);
    check(old.levels()[kEnginePath] == 3 && old.upgrade_bought(kEnginePath, 3) && !old.upgrade_bought(kEnginePath, 1),
          "it keeps its level 3");
    check(old.buy_upgrade(kEnginePath, 1) == Purchase::Bought && old.buy_upgrade(kEnginePath, 2) == Purchase::Bought,
          "the missing levels can be bought");
}

// Level 1 of the engine is owned but taken off: the autopilot has to fit it before it can buy level 2.
NFSU_TEST_DATA(shop_level_autopilot) {
    Career c = rich_career(game_dir);
    c.buy_upgrade(kEnginePath, 1);
    c.buy_upgrade(kEnginePath, 0);
    Shop shop(game_dir, c);
    autopilot::MenuPilot pilot;
    for (int i = 0; i < 1000 && shop.flow.screen() != Screen::Garage; ++i) {
        const autopilot::MenuStep step = pilot.step(shop.flow, c);
        if (step.key) shop.press({*step.key});
    }
    check(c.all_unlocked_upgrades_bought() && c.levels()[kEnginePath] == 3 && shop.flow.screen() == Screen::Garage,
          "all levels in order, then out");
}
