// Mark of newly unlocked parts and the level icon, both in the bar MU_HorizontalBrowserBack.fng
// (docs/module-garage.md, "New parts and the level icon").
#include <algorithm>
#include <array>
#include <cstring>

#include "core/hash.h"
#include "frontend/feng_text.h"
#include "frontend/garage_screens.h"
#include "game/career.h"

namespace nfsu::frontend {

namespace {

// Rows of the price list, as in visual_price_row().
constexpr int kDecalRow = 1, kRimRow = 3, kPaintRow = 0;
constexpr int kVisualRows = 16;
// The original leaves the row 15 of the wide body out (0x5a414c).
constexpr std::array<int, 6> kBodyRows = {5, 8, 9, 11, 12, 13};
constexpr std::array<int, 5> kAccessoryRows = {2, 4, 6, 10, 14};

template <class Rows>
bool any_new(const Career& career, const Rows& rows) {
    return std::any_of(rows.begin(), rows.end(), [&](int row) { return career.new_part_level(row) > 0; });
}

bool any_visual_new(const Career& career) {
    for (int row = 0; row < kVisualRows; ++row)
        if (career.new_part_level(row) > 0) return true;
    return false;
}

bool any_performance_new(const Career& career) {
    for (int path = 0; path < kUpgradePaths; ++path)
        if (career.new_part_level(upgrade_category(path)) > 0) return true;
    return false;
}

// Level that opens a decal zone (0x5100a5): the windows are free, doors and panels level 2, the hood level 3.
int zone_level(DecalZone zone) {
    if (zone == DecalZone::Windshield || zone == DecalZone::RearWindow) return 1;
    return zone == DecalZone::Hood ? 3 : 2;
}

}  // namespace

// 0x4f9b70: the pictures of two languages have a letter of their own.
void GarageScreens::show_level_icon(PackagePlayer& bar, int level) const {
    const auto playing_in = [&](const char* name) { return language_ && std::strcmp(language_->name, name) == 0; };
    const char* icon = level <= 0   ? (playing_in("German") ? "UPGRADE_LEVEL_STOCK_F" : "UPGRADE_LEVEL_STOCK")
                       : level == 1 ? "UPGRADE_LEVEL_1"
                       : level == 2 ? "UPGRADE_LEVEL_2"
                       : level == 3 ? "UPGRADE_LEVEL_3"
                                    : (playing_in("Spanish") ? "UPGRADE_LEVEL_UNIQUE_E" : "UPGRADE_LEVEL_UNIQUE");
    const int mark = find_named(bar, "UpgradeLevelIcon");
    bar.set_texture(mark, string_hash(icon));
    bar.set_visible(mark, mark >= 0);
}

// 0x50fc92, 0x50fca4: the windows are never new.
bool GarageScreens::zone_new(DecalZone zone) const {
    return career_mode() && zone_level(zone) > 1 && career_->new_part_level(kDecalRow) == zone_level(zone);
}

// Vinyls are new in every mode, all else only in the career (0x504d20, 0x5058e1, 0x5062ed, 0x512df9). The brands of
// rims and the menu of the paint never have the mark (0x50cfc5, 0x50c509).
bool GarageScreens::is_new(const Entry& entry) const {
    const bool career = career_mode();
    const LiveryShop shop = livery();
    const bool vinyls = shop.any_vinyl_new();
    if (entry.performance) return career && any_performance_new(*career_);
    switch (entry.next.kind) {
        case Kind::Visual:
            return vinyls || (career && any_visual_new(*career_));
        case Kind::Body:
            return career && any_new(*career_, kBodyRows);
        case Kind::RimBrands:
            return career && career_->new_part_level(kRimRow) > 0;
        case Kind::Accessories:
            return career && any_new(*career_, kAccessoryRows);
        case Kind::PaintMod:
            return career && career_->new_part_level(kPaintRow) > 0;
        case Kind::DecalZones:
            return career && career_->new_part_level(kDecalRow) > 0;
        case Kind::VinylLayers:
            return vinyls;
        case Kind::VinylGroup:
            return shop.type_new(entry.next.type);
        case Kind::VinylList:
            return shop.group_new(entry.next.group);
        case Kind::Parts:
            return career && kind() != Kind::RimBrands &&
                   career_->new_part_level(visual_price_row(category_slot(entry.next.category))) > 0;
        default:
            return false;
    }
}

bool GarageScreens::selection_new() const {
    const Page& p = pages_.back();
    switch (p.kind) {
        case Kind::DecalZones:
            return zone_new(DecalZone(p.index));
        case Kind::DecalLayout:  // these three leave the mark of the zone standing
        case Kind::DecalPlace:
        case Kind::DecalBrands:
            return zone_new(p.zone);
        case Kind::Parts: {
            const ShopItem* item = selected();
            return item && career_mode() && item->level > 0 &&
                   career_->new_part_level(visual_price_row(item->slot)) == item->level;
        }
        case Kind::VinylList:
            return selected() && livery().vinyl_new(*selected()->part);
        default:
            break;
    }
    if (!is_list(p.kind)) return false;
    const std::vector<Entry> list = entries();
    return p.index < list.size() && is_new(list[p.index]);
}

// Lists of parts and vinyls (0x508188, 0x50e1aa, 0x50f290, 0x4e60c0) and the decal zones (0x5100f7), no other page.
std::optional<int> GarageScreens::level_shown() const {
    const Page& p = pages_.back();
    if (p.kind == Kind::DecalZones) return zone_level(DecalZone(p.index));
    if ((p.kind == Kind::Parts || p.kind == Kind::VinylList) && selected()) return selected()->level;
    return std::nullopt;
}

void GarageScreens::show_marks(PackagePlayer& bar) const {
    show_named(bar, "Unlocked_Icon", selection_new());
    if (const std::optional<int> level = level_shown()) show_level_icon(bar, *level);
}

}  // namespace nfsu::frontend
