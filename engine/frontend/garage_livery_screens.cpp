// Vinyl- und Aufkleberseiten der Garage (frontend/garage_screens.h). Ablauf: Vinyls Ebene -> Art -> Gruppe -> Liste,
// Aufkleber Zone -> Layout -> Platz -> Marke (0x4e2a00..0x4e6390, 0x50fb00..0x512900).
#include <algorithm>

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/garage_screens.h"
#include "frontend/icon_row.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kStockPaint = 0x1fe3a85a;    // "You cannot paint stock parts." (0x50c5f0)
constexpr uint32_t kReplaceVinyl = 0x897dc3d1;  // "Replace This Vinyl or Remove Completely ?"
constexpr uint32_t kReplace = 0x62ac06db, kRemove = 0x7758f62d;
constexpr uint32_t kRemoveHood = 0x8c5249b2;   // "Hood decals can only be applied to stock hoods."
constexpr uint32_t kClearZone = 0x571dddc6;    // "... conflicts with a previously applied layout."
constexpr uint32_t kRemoveDecal = 0x7a45b5c5;  // "Remove Decal"
constexpr uint32_t kLayout1 = 0x8c1ed0ae;      // "Layout 1", "Layout 2" danach
constexpr uint32_t kPlace1 = 0x6bc2ecf0;       // "Slot 1", bis "Slot 8" fortlaufend

// Arten und Gruppen: Sprachtext und Symbol (0x4e40d0, 0x4e4c40).
struct VinylText {
    uint32_t label;
    const char* icon;
};
constexpr VinylText kTypes[kVinylTypes] = {{0x0fe10f96, "VINYL_GROUP_MANUFACTURAR_NAME"},
                                           {0x0fdb225b, "VINYL_GROUP_MANUFACTURAR_HOOD_LOGO"},
                                           {0xd3f477de, "VINYL_GROUP_MANUFACTURAR_LOGO"},
                                           {0x0fd7d6bf, "VINYL_GROUP_BODY_VINYL"},
                                           {0x916b1508, "VINYL_GROUP_UNIQUES"}};

VinylText group_text(int group) {
    switch (group) {
        case 0:
            return {0x695654a8, "VINYL_GROUP_TEAR"};
        case 1:
            return {0x20693e72, "VINYL_GROUP_TEAR_HOOD"};
        case 2:
            return {0x17019c53, "VINYL_GROUP_STRIPES"};
        case 3:
            return {0xbc76639d, "VINYL_GROUP_STRIPES_HOOD"};
        case 4:
            return {0x16b5ce67, "VINYL_GROUP_SPLASH"};
        case 5:
            return {0x08a07001, "VINYL_GROUP_MODERN"};
        case 6:
            return {0x43935e4b, "VINYL_GROUP_MODERN_HOOD"};
        case 7:
            return {0x932768e1, "VINYL_GROUP_FLAMES"};
        case 8:
            return {0x38abc72b, "VINYL_GROUP_FLAMES_HOOD"};
        case 9:
            return {0xf2173020, "VINYL_GROUP_LIGHTNING"};
        case 11:
            return {0x694ec516, "VINYL_GROUP_FLAGS"};
        case 12:
            return {0x192d84da, "VINYL_GROUP_TRIBAL"};
        case 13:
            return {0x4be137a4, "VINYL_GROUP_TRIBAL_HOOD"};
        case 14:
            return {0x69580c2c, "VINYL_GROUP_WILD"};
        case 15:
            return {kTypes[4].label, kTypes[4].icon};
        case 16:
            return {kTypes[2].label, kTypes[2].icon};
        default:
            return {kTypes[3].label, kTypes[3].icon};
    }
}

// Zonen: Sprachtext, Symbol und Namensstamm der Layout- und Platzsymbole (0x50fb00, 0x5118b0).
struct ZoneText {
    uint32_t label;
    const char* icon;
    const char* stem;
};
constexpr ZoneText kZones[kDecalZoneCount] = {
    {0x46a798ac, "DECAL_ZONE_WINDSHIELD", "DECAL_WINDSHIELD"},
    {0x4b5a083a, "DECAL_ZONE_REARWINDOW", "DECAL_REAR_WINDOW"},
    {0x542f8a37, "DECAL_ZONE_LEFTDOOR", "DECAL_LEFTDOOR"},
    {0xfd12c62a, "DECAL_ZONE_RIGHTDOOR", "DECAL_RIGHTDOOR"},
    {0xdaf24433, "DECAL_ZONE_LEFTPANEL", "DECAL_LREAR_QP"},
    {0xa03cfe86, "DECAL_ZONE_RIGHTPANEL", "DECAL_RREAR_QP"},
    {0xf2b1f5a3, "DECAL_ZONE_HOOD", "DECAL_HOOD"},
};

bool two_layouts(DecalZone zone) {
    return zone == DecalZone::LeftPanel || zone == DecalZone::RightPanel || zone == DecalZone::Hood;
}

std::string place_icon(DecalZone zone, int layout, int place) {
    std::string icon = kZones[int(zone)].stem;
    if (zone == DecalZone::Hood) icon += layout == 0 ? "_L1" : "_L2";
    if (zone == DecalZone::LeftPanel || zone == DecalZone::RightPanel) icon += "_L2";
    return icon + "_SLOT" + std::to_string(place + 1);
}

// Das gewählte Symbol mit seinen Nachbarn.
void show_neighbours(PackagePlayer& page, const std::vector<std::string>& all, size_t at) {
    show_event_thumbs(page, all, std::min(at, all.empty() ? 0 : all.size() - 1));
}

}  // namespace

std::vector<GarageScreens::Entry> GarageScreens::livery_entries() const {
    std::vector<Entry> out;
    const Page& p = pages_.back();
    // Jeder Eintrag erbt Ebene, Zone und Layout der Seite.
    auto add = [&](uint32_t label, const std::string& icon, Kind k, bool locked) -> Page& {
        Entry e{label, {}, icon, p};
        e.next.kind = k;
        e.next.index = 0;
        e.locked = locked;
        out.push_back(e);
        return out.back().next;
    };
    LiveryShop shop = livery();
    switch (p.kind) {
        case Kind::VinylType:
            for (int t = 0; t < kVinylTypes; ++t) {
                const VinylType type = VinylType(t);
                if (!shop.type_listed(type)) continue;
                const std::vector<int> groups = vinyl_groups(type);
                const bool locked =
                    std::none_of(groups.begin(), groups.end(), [&](int g) { return shop.group_unlocked(g); });
                const bool grouped = groups.size() > 1;
                Page& next = add(kTypes[t].label, kTypes[t].icon, grouped ? Kind::VinylGroup : Kind::VinylList, locked);
                next.type = type;
                next.group = groups.front();
            }
            break;
        case Kind::VinylGroup:
            for (int g : vinyl_groups(p.type)) {
                if (!shop.group_listed(g)) continue;
                const VinylText t = group_text(g);
                add(t.label, t.icon, Kind::VinylList, !shop.group_unlocked(g)).group = g;
            }
            break;
        case Kind::DecalZones:
            for (int z = 0; z < kDecalZoneCount; ++z) {
                const DecalZone zone = DecalZone(z);
                add(kZones[z].label, kZones[z].icon, Kind::DecalPlace, !shop.zone_unlocked(zone)).zone = zone;
            }
            break;
        case Kind::DecalLayout:
            for (int l = 0; l < int(shop.layouts(p.zone).size()) && l < 2; ++l)
                add(kLayout1 + uint32_t(l), std::string(kZones[int(p.zone)].stem) + "_LAYOUT" + std::to_string(l + 1),
                    Kind::DecalPlace, false)
                    .layout = l;
            break;
        case Kind::DecalPlace:
            for (int k = 0; k < decal_places(p.zone, p.layout); ++k)
                add(kPlace1 + uint32_t(k), place_icon(p.zone, p.layout, k), Kind::DecalBrands, false).place = k;
            break;
        default:
            break;
    }
    return out;
}

const std::vector<DecalBrand>& GarageScreens::brands() const {
    brands_ = livery().decal_brands();
    return brands_;
}

const DecalBrand* GarageScreens::brand_at(size_t index) const {
    const std::vector<DecalBrand>& all = brands();
    return index == 0 || index > all.size() ? nullptr : &all[index - 1];
}

const CarPart* GarageScreens::decal_at(size_t index) const {
    const DecalBrand* b = brand_at(index);
    if (!b) return nullptr;
    const bool black = pages_.back().black_brands.count(b->brand) != 0;
    return black && b->black ? b->black : b->white ? b->white : b->black;
}

DecalColour GarageScreens::other_decal_colour() const {
    if (kind() != Kind::DecalBrands) return DecalColour::Black;
    const Page& p = pages_.back();
    const DecalBrand* b = brand_at(p.index);
    return b && p.black_brands.count(b->brand) != 0 ? DecalColour::White : DecalColour::Black;
}

// The page opens on the brand that was last chosen with Accept, on any place, and every brand starts with white. What
// is on the car counts for neither (0x511ff0 at 0x5122f1, 0x511bf0).
void GarageScreens::select_brand(Page& page) const {
    page.index = 0;
    const std::vector<DecalBrand>& all = brands();
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].brand == last_decal_brand_) page.index = i + 1;
}

GarageScreens::Result GarageScreens::accept_entry(const Entry& entry) {
    if (entry.performance) return Result::Performance;
    Page next = entry.next;
    next.icon = entry.icon;
    switch (kind()) {
        case Kind::Body:
            if (entry.locked) return Result::Refused;
            break;
        case Kind::PaintMod:
            if (!shop_->area_paintable(next.area)) {
                notice(kStockPaint);
                return Result::Stay;
            }
            break;
        case Kind::DecalZones:
            if (entry.locked) return Result::Stay;
            if (next.zone == DecalZone::Hood && livery().custom_hood()) {
                asked_ = next;
                ask(Ask::RemoveHood, Dialog{kRemoveHood, true});
                return Result::Stay;
            }
            return open_zone(next);
        case Kind::DecalLayout:
            if (livery().layout_conflicts(next.zone, next.layout)) {
                asked_ = next;
                ask(Ask::ClearZone, Dialog{kClearZone, true});
                return Result::Stay;
            }
            return open_layout(next);
        default:
            break;
    }
    if (next.kind == Kind::DecalBrands) select_brand(next);
    enter(next);
    return Result::Changed;
}

// Seitenteile und Haube wählen erst das Layout, die Scheiben gehen gleich zur Marke (0x5101f0).
GarageScreens::Result GarageScreens::open_zone(Page page) {
    page.index = 0;
    page.layout = 0;
    page.place = 0;
    if (two_layouts(page.zone)) {
        page.kind = Kind::DecalLayout;
        const int now = livery().installed_layout(page.zone);
        page.index = size_t(std::max(0, now));
        enter(page);
        return Result::Changed;
    }
    return open_layout(page);
}

GarageScreens::Result GarageScreens::open_layout(const Page& page) {
    Page next = page;
    next.index = 0;
    next.kind = Kind::DecalPlace;
    if (decal_places(next.zone, next.layout) == 1) {
        next.kind = Kind::DecalBrands;
        next.place = 0;
        select_brand(next);
    }
    enter(next);
    return Result::Changed;
}

void GarageScreens::livery_move(int dx, int dy) {
    Page& p = pages_.back();
    if (dx != 0) {
        // Stops at the first and the last layer (0x4e352f, 0x4e36a0), only the exchange goes round (0x4e3750).
        p.index = size_t(std::clamp(int(p.index) + (dx < 0 ? -1 : 1), 0, int(kVinylMenuLayers) - 1));
        return;
    }
    // Auf und Ab schieben die Ebene (im Spiel zwei Controllertasten).
    const size_t to = (p.index + kVinylMenuLayers + size_t(dy < 0 ? -1 : 1)) % kVinylMenuLayers;
    LiveryShop shop = livery();
    if (!shop.layer_vinyl(int(p.index)) && !shop.layer_vinyl(int(to))) return;
    shop.swap_layers(int(p.index), int(to));
    p.index = to;
    changed();
}

GarageScreens::Result GarageScreens::accept_layer() {
    const Page& p = pages_.back();
    Page next;
    next.kind = Kind::VinylType;
    next.vinyl_layer = int(p.index);
    if (!livery().layer_vinyl(int(p.index))) {
        enter(next);
        return Result::Changed;
    }
    asked_ = next;
    ask(Ask::ReplaceVinyl, Dialog{kReplaceVinyl, true, kReplace, kRemove});
    return Result::Stay;
}

GarageScreens::Result GarageScreens::accept_vinyl() {
    const ShopItem* item = selected();
    if (!item || item->locked) return Result::Stay;
    if (shop_->is_installed(*item))
        notice(refusal_text::kInstalled);
    else
        ask(Ask::InstallVinyl, Dialog{question_text::kInstallPart, true});
    return Result::Stay;
}

GarageScreens::Result GarageScreens::accept_decal() {
    const Page& p = pages_.back();
    const CarPart* decal = decal_at(p.index);
    const uint32_t there = part_choice(shop_->installed(), decal_texture_slot(p.zone, p.place));
    if (decal && decal->part_hash == there)
        notice(refusal_text::kInstalled);
    else if (decal || there) {
        if (decal)
            last_decal_brand_ = decal->brand_hash;  // before the answer, "Remove Decal" does not count (0x512900)
        ask(Ask::Decal, Dialog{decal ? question_text::kInstallPart : kRemoveDecal, true});
    }
    return Result::Stay;
}

CarPartChoices GarageScreens::livery_preview() const {
    const Page& p = pages_.back();
    if (p.kind == Kind::VinylList) {
        const ShopItem* item = selected();
        return item ? livery().preview_vinyl(*item, p.vinyl_layer) : shop_->installed();
    }
    return livery().preview_decal(p.zone, p.layout, p.place, decal_at(p.index));
}

void GarageScreens::show_layers(PackagePlayer& page, const LanguageTable& language) {
    const Page& p = pages_.back();
    LiveryShop shop = livery();
    const int highlight = find_named(page, "select_box_line");
    for (int layer = 0; layer < kVinylMenuLayers; ++layer) {
        const int thumb = find_named(page, "Vinyl_Thumb_" + std::to_string(layer + 1));
        if (thumb < 0) continue;
        const CarPart* vinyl = shop.layer_vinyl(layer);
        page.set_texture(thumb, feng_hash(vinyl ? std::string(group_text(vinyl->sub).icon)
                                                : "VINYL_LAYER_" + std::to_string(layer + 1)));
        if (size_t(layer) != p.index || highlight < 0) continue;
        // "select_box_line" ist 128 x 64 wie die Vorschaubilder; deren Gruppe liegt bei y = -167.
        const ObjectData& d = page.state(size_t(highlight)).data;
        const float x = page.state(size_t(thumb)).data.f(data_offset::Position);
        page.place(highlight, x, d.f(data_offset::Position + 1), 128, 64, 255);
    }
    const CarPart* vinyl = shop.layer_vinyl(int(p.index));
    std::u16string heading = widen("Layer " + std::to_string(p.index + 1));
    if (vinyl) heading += u": " + widen(vinyl->name);
    set_named_text(page, "Vinyl_Layer", heading);
    if (const std::u16string* s = language.find(0x0645f90e)) set_named_text(page, "Vinyl_layer_heading", *s);
    const bool colourable = vinyl && vinyl_remap_colours(*vinyl) > 0;
    show_named(page, "COLOUR_VINYL_BUTTON", colourable);
    for (const char* n : {"HelpIcon", "font_arial"}) show_named(page, n, false);
}

void GarageScreens::show_vinyls(PackagePlayer& page) {
    const Page& p = pages_.back();
    const ShopItem* item = selected();
    const std::string icon = group_text(p.group).icon;
    std::vector<std::string> icons;
    size_t at = 0;
    if (p.index > 0) icons.push_back(icon), at = 1;
    if (item) icons.push_back(icon);
    if (p.index + 1 < items().size()) icons.push_back(icon);
    show_neighbours(page, icons, at);
    std::u16string heading;
    if (item) heading = widen(item->part->name) + (shop_->is_installed(*item) ? u" (INSTALLED)" : u"");
    set_named_text(page, "GarageVinylMenuHeading", heading);
    show_named(page, "LockedIcon", item && item->locked);
    show_named(page, "OptionsIcon", false);
}

void GarageScreens::show_decals(PackagePlayer& page, const LanguageTable& language) {
    const Page& p = pages_.back();
    const std::vector<DecalBrand>& all = brands();
    std::vector<std::string> icons{"GENERIC_REMOVE"};
    for (const DecalBrand& b : all) icons.push_back(b.icon.empty() ? "GENERICPLACEHOLDER" : b.icon);
    show_neighbours(page, icons, p.index);
    const CarPart* decal = decal_at(p.index);
    std::u16string heading;
    if (decal) {
        const uint32_t there = part_choice(shop_->installed(), decal_texture_slot(p.zone, p.place));
        heading = widen(decal->name) + (decal->part_hash == there ? u" (INSTALLED)" : u"");
    } else if (const std::u16string* s = language.find(kRemoveDecal)) {
        heading = *s;
    }
    set_named_text(page, "GarageDecalsHeading", heading);
    // "DecalColorText" is the console hint: 0x512690 hides it, the bar has the caption (MenuBar::offer_decal_colour).
    for (const char* n : {"DecalColorText", "PartsPriceGroup", "PartsPrice"}) show_named(page, n, false);
}

}  // namespace nfsu::frontend
