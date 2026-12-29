// The decals of the bought brands: what a purchase opens (game/decal_brands.h, Garage::brands), the way through the
// performance shop, and the save.
#include <algorithm>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "assets/part_packages.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "frontend/language.h"
#include "game/career.h"
#include "game/decal_brands.h"
#include "game/livery_shop.h"
#include "game/parts_shop.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

constexpr int kEnginePath = 2;
// Modes of PartsShop.
constexpr bool kCareer = true, kCustomizeRide = false;

struct Data {
    CarPartDatabase parts;
    std::vector<CarTypeInfo> cars;
    Career career;
};

// A career far enough on to have the first levels unlocked and money for them.
Data load_rich(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    Data d{CarPartDatabase::load(globalb), load_car_types(globalb),
           Career(load_career_events(frontb), load_upgrade_prices(frontb))};
    d.career.new_game("MIATA", 1, 0);
    for (uint32_t id = 1; id <= 60; ++id)
        if (d.career.event(id)) d.career.start_event(id), d.career.win_event(id, 1);
    return d;
}

std::set<uint32_t> offered(const Data& d, Career& career, bool career_mode) {
    const auto miata =
        std::find_if(d.cars.begin(), d.cars.end(), [](const CarTypeInfo& c) { return c.name == "MIATA"; });
    PartsShop parts(d.parts, *miata, career, career_mode);
    const std::vector<StyleReward> no_rewards;
    std::set<uint32_t> out;
    for (const DecalBrand& b : LiveryShop(parts, no_rewards).decal_brands()) out.insert(b.brand);
    return out;
}

std::set<uint32_t> with(std::set<uint32_t> brands, const std::vector<const char*>& names) {
    for (const char* n : names) brands.insert(string_hash(n));
    return brands;
}

void press(FrontEndFlow& flow, const std::vector<MenuKey>& keys) {
    for (const MenuKey key : keys) {
        flow.press(key);
        flow.update(500);
    }
}

}  // namespace

NFSU_TEST(decal_brands_save) {
    Career a({}), b({});
    a.new_game("MIATA", 1, 0);
    const std::string old = a.save();
    check(old.find("brands") == std::string::npos && b.load(old) && b.garage().brands.empty(),
          "a save without the line loads");
    a.garage().brands = {0x4c6u, 0xfd189ef6u};
    check(b.load(a.save()) && b.garage().brands == a.garage().brands, "the save keeps the brands");
    check(b.load(old) && b.garage().brands.empty(), "loading an old save forgets them");
    a.begin_prolog();
    check(a.garage().brands.empty(), "so does a new career");

    for (const char* broken : {"12,x", "123456789", ",", "-1"}) {
        std::istringstream in(broken);
        Garage g;
        bool known = false;
        check(!g.load_line("brands", in, known) && known, std::string("refused: ") + broken);
    }
}

// Every brand of the packages leads to its decals, in every language of the copy.
NFSU_TEST_DATA(decal_brands_of_packages) {
    const CarPartDatabase parts = CarPartDatabase::load(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    std::set<int> numbers;
    for (const PartPackage& p : load_part_packages(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))))
        numbers.insert(p.brands.begin(), p.brands.end());

    int languages = 0;
    for (const char* name : {"English", "German", "French", "Italian", "Spanish", "Swedish", "Dutch", "Korean"}) {
        const std::string path = path_join(game_dir, std::string("Languages/") + name + ".bin");
        if (!file_exists(path)) continue;
        const LanguageTable language = LanguageTable::load(ChunkFile::load(path));
        if (!language.filled()) continue;
        ++languages;
        const auto brand = [&](int number) {
            return decal_brand_named(parts, to_utf8(language_label(language, "BRAND_" + std::to_string(number))));
        };
        std::set<int> without;
        std::set<uint32_t> hashes;
        for (const int n : numbers)
            if (const uint32_t b = brand(n))
                hashes.insert(b);
            else
                without.insert(n);
        check(without == std::set<int>{34, 52}, std::string(name) + ": only Kumho and Wilwood have no decals");
        check(hashes.size() + without.size() == numbers.size(), std::string(name) + ": no two brands share decals");
        check(brand(5) == string_hash("APEX") && brand(6) == string_hash("APEXI") && brand(22) == string_hash("HKS") &&
                  brand(23) == string_hash("NOS") && brand(25) == string_hash("HNR") && brand(39) == string_hash("NX"),
              std::string(name) + ": names that differ from the short one");
    }
    check(languages > 0, "no language file");
    check(decal_brand_named(parts, "BRAND_34") == 0 && decal_brand_named(parts, "") == 0, "no name, no decals");
}

NFSU_TEST_DATA(decal_brands_performance_shop) {
    Data d = load_rich(game_dir);
    Career& c = d.career;
    const std::set<uint32_t> before = offered(d, c, kCareer);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&c);
    flow.open_career_garage();
    press(flow, {MenuKey::Right, MenuKey::Accept});
    for (int i = 0; i < 9 && flow.career_screens().shop().path() != kEnginePath; ++i) press(flow, {MenuKey::Down});

    press(flow, {MenuKey::Right, MenuKey::Accept, MenuKey::Accept});
    check(flow.asking() && offered(d, c, kCareer) == before, "looking at the brands opens nothing");
    press(flow, {MenuKey::Accept});
    // Brand Package 1 of engine level 1.
    const std::set<uint32_t> first = with(before, {"AEM", "AROSPEED", "DC", "INJEN", "HKS"});
    check(c.levels()[kEnginePath] == 1 && first.size() == before.size() + 5 && offered(d, c, kCareer) == first,
          "the purchase opens exactly the five brands of the package");
    check(offered(d, c, kCustomizeRide).count(string_hash("INJEN")) != 0, "for the cars of CUSTOMIZE RIDE too");

    // Off and on again with Brand Package 2: nobody pays, nothing opens.
    c.buy_upgrade(kEnginePath, 0);
    press(flow, {MenuKey::Accept});
    check(flow.screen() == Screen::UgBrand && c.levels()[kEnginePath] == 0, "the brands of an owned level");
    press(flow, {MenuKey::Right, MenuKey::Accept, MenuKey::Accept});
    check(c.levels()[kEnginePath] == 1 && offered(d, c, kCareer) == first, "installing an owned level opens nothing");

    Data loaded = load_rich(game_dir);
    check(loaded.career.load(c.save()) && offered(loaded, loaded.career, kCareer) == first, "open after save and load");
}

NFSU_TEST_DATA(decal_brands_rims) {
    Data d = load_rich(game_dir);
    Career& c = d.career;
    const std::set<uint32_t> before = offered(d, c, kCareer);
    const auto miata =
        std::find_if(d.cars.begin(), d.cars.end(), [](const CarTypeInfo& t) { return t.name == "MIATA"; });
    const std::vector<ShopItem> rims =
        PartsShop(d.parts, *miata, c, kCareer).items(PartCategory::Rims, string_hash("BBS"));
    const auto rim = std::find_if(rims.begin(), rims.end(), [](const ShopItem& i) { return i.price > 0 && !i.locked; });
    check(rim != rims.end(), "a rim of BBS for sale");
    if (rim == rims.end()) return;
    PartsShop(d.parts, *miata, c, kCustomizeRide).install(*rim);
    PartsShop shop(d.parts, *miata, c, kCareer);
    check(shop.install(*rim) == Purchase::Bought && offered(d, c, kCareer) == with(before, {"BBS"}),
          "a bought rim opens the decals of its maker");
}
