#include "frontend/garage_screens.h"

#include <algorithm>

#include "core/log.h"
#include "frontend/career_map.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "game/car_reputation.h"

namespace nfsu::frontend {
namespace {

// "Your bankroll is too low to buy this part" (GaragePartsBrowser::IsBuyingPart 0x508620).
constexpr uint32_t kTooExpensive = 0x2c0344a3;
constexpr uint32_t kApplyPaint = 0x1a99a17f;  // "Apply this Paint?"
constexpr uint32_t kBuyLevel2 = 0x8b02a985;   // "Buy Level 2 Paints ?"
constexpr uint32_t kBuyLevel3 = 0x77447e66;   // "Buy Level 3 Paints ?"
constexpr uint32_t kCustomHood = 0x169b8024;  // "Installing a custom hood will remove all hood decals."
// Sprachtexte der Auswahlseiten (Konstruktoren 0x504be0, 0x505780, 0x506210, 0x512d10).
constexpr uint32_t kVisual = 0x80f95bd3;
constexpr uint32_t kPerformance = 0x02d0e7f1;
constexpr uint32_t kTradeIn = 0x55da25c5;  // "Trade In", 0x504e84
constexpr uint32_t kBody = 0x001371ad;
constexpr uint32_t kRims = 0x001c1f5a;
constexpr uint32_t kAccessories = 0xa12c3d13;
constexpr uint32_t kPaint = 0x0377653b;
constexpr uint32_t kDecals = 0x56ab04cb;
constexpr uint32_t kVinyl = 0x03e871f1;

constexpr int kColourFields = 60;  // ColorElement_1..60 in PC_ColorPicker

// Je Bereich (PaintArea): Eintrag im Lackmenü (0x50c0f0) und Überschrift der Farbwahl (0x4d7a30).
struct AreaText {
    uint32_t entry, heading;
    const char* icon;
};
constexpr AreaText kAreas[kPaintAreas] = {
    {0xa3b76154, 0xdc339c44, "PAINT_MOD_BASE"},
    {0xd223f84a, 0xf1bd5749, "PAINT_MOD_PART_RIMS"},
    {0xa8d7e6ed, 0xdb8099eb, "PAINT_MOD_PART_SPOILER"},
    {0x4e875a92, 0x343216e4, "PAINT_MOD_PART_ENGINE_ACCENT"},
    {0x87b7eb73, 0x9374c3e5, "PAINT_MOD_PART_BRAKE_CALIPERS"},
    {0xa6343aec, 0xa6343aec, "PAINT_MOD_PART_MUFFLER_TIP"},
};
constexpr uint32_t kVinylColourHeading = 0x92af441f;  // "Vinyl Color 1", 2..4 direkt danach

// Name der Farbgruppe (0x4d7af0).
uint32_t group_text(uint32_t brand) {
    if (brand == paint_finish(1)) return 0xa687aa13;  // "Metallic Paint"
    if (brand == paint_finish(2)) return 0xd604bd5e;  // "Pearlescent Paint"
    if (brand == vinyl_colour_brand()) return 0x3abf7e22;
    if (brand == string_hash("CALIPER")) return 0x92be98c0;
    if (brand == string_hash("HOSE")) return 0xd651f88a;
    if (brand == string_hash("RIM")) return 0x2d4daee3;
    if (brand == string_hash("MUFFLER")) return 0x40a99fd9;
    return 0xd63e2bb0;  // "Gloss Paint"
}

// Reihenfolge und Zeilen der Farbwahl: Stufe 1 hat eine Zehnerreihe, Stufe 2 zwei, Stufe 3 drei.
int first_field(int level) {
    return level <= 1 ? 1 : level == 2 ? 11 : 31;
}

}  // namespace

void GarageScreens::set_data(std::shared_ptr<const CarPartDatabase> parts, std::vector<CarTypeInfo> cars,
                             std::vector<StyleReward> rewards) {
    parts_ = std::move(parts);
    cars_ = std::move(cars);
    rewards_ = std::move(rewards);
}

bool GarageScreens::open(Career& career, const std::string& car, bool career_mode) {
    close();
    const auto it = std::find_if(cars_.begin(), cars_.end(), [&](const CarTypeInfo& c) { return c.name == car; });
    if (!parts_ || it == cars_.end()) return false;
    career_ = &career;
    shop_ = std::make_unique<PartsShop>(*parts_, *it, career, career_mode);
    pages_ = {Page{}};
    return true;
}

void GarageScreens::close() {
    shop_.reset();
    pages_.clear();
    items_.clear();
    brands_.clear();
    offers_.clear();
    items_valid_ = false;
    dialog_.reset();
    asking_ = Ask::None;
    hood_confirmed_ = false;
}

const std::string& GarageScreens::car() const {
    static const std::string none;
    if (const TradeOffer* o = offer()) return o->car.name;
    return shop_ ? shop_->car().name : none;
}

const char* GarageScreens::package() const {
    switch (kind()) {
        case Kind::Hub:
            return "MU_Garage.fng";
        case Kind::Visual:
            return "MU_GaragePartsChooseVisual.fng";
        case Kind::Body:
            return "MU_GaragePartsCategoryVisual.fng";
        case Kind::Accessories:
            return "MU_GarageAccessoriesCategory.fng";
        case Kind::RimBrands:
            return "MU_GarageRimsBrandBrowser.fng";
        case Kind::Parts:
            return "MU_GaragePartsBrowser.fng";
        case Kind::PaintMod:
            return "MU_GaragePaintMod.fng";
        case Kind::Paint:
            return "PC_ColorPicker.fng";
        case Kind::VinylLayers:
            return "MU_GarageVinylLayerV2.fng";
        case Kind::VinylType:
            return "MU_GarageVinylType.fng";
        case Kind::VinylGroup:
            return "MU_GarageVinylGroup.fng";
        case Kind::VinylList:
            return "MU_GarageVinylBrowser.fng";
        case Kind::DecalZones:
            return "MU_GarageDecals_Zone.fng";
        case Kind::DecalLayout:
            return "MU_GarageDecals_Size.fng";
        case Kind::DecalPlace:
            return "MU_GarageDecals_Slot.fng";
        case Kind::DecalBrands:
            return "MU_GarageDecals_Brand.fng";
        case Kind::Trade:
            return "MU_UG_TradeCareerCar.fng";
        case Kind::TradeStats:
            return "MU_PerformanceStats.fng";
        case Kind::TradeConfirm:
            return "MU_UG_TradeCarConfirm.fng";
    }
    return "MU_Garage.fng";
}

bool GarageScreens::own_bar() const {
    return kind() == Kind::Paint || kind() == Kind::VinylLayers || kind() == Kind::TradeStats ||
           kind() == Kind::TradeConfirm;
}

bool GarageScreens::is_list(Kind k) const {
    return k != Kind::Parts && k != Kind::Paint && k != Kind::VinylLayers && k != Kind::VinylList &&
           k != Kind::DecalBrands && k != Kind::Trade && k != Kind::TradeStats && k != Kind::TradeConfirm;
}

std::vector<GarageScreens::Entry> GarageScreens::entries() const {
    std::vector<Entry> out;
    if (!shop_ || pages_.empty()) return out;
    auto page = [&](uint32_t label, const char* icon, Kind k) {
        Entry e{label, {}, icon, Page{}};
        e.next.kind = k;
        out.push_back(e);
    };
    auto parts = [&](uint32_t label, const char* icon, PartCategory category) {
        page(label, icon, Kind::Parts);
        out.back().next.category = category;
    };
    switch (kind()) {
        case Kind::Hub:
            page(kVisual, "BROWSER_VISUAL", Kind::Visual);
            if (shop_->career_mode()) {
                page(kPerformance, "BROWSER_PERFORMANCE", Kind::Hub);
                out.back().performance = true;
                if (ratings_) page(kTradeIn, "BROWSER_TRADE_IN", Kind::Trade);
            }
            break;
        case Kind::Visual:
            page(kBody, "VISUAL_PART_BODY", Kind::Body);
            page(kRims, "VISUAL_PART_RIMS", Kind::RimBrands);
            page(kAccessories, "VISUAL_PART_ACCESSORIES", Kind::Accessories);
            page(kPaint, "VISUAL_PART_PAINT", Kind::PaintMod);
            page(kDecals, "VISUAL_PART_DECALS", Kind::DecalZones);
            // CUSTOMIZE RIDE ohne ein freies Vinyl hat den Eintrag nicht (0x505780).
            if (livery().any_vinyl_listed()) page(kVinyl, "VISUAL_PART_VINYL", Kind::VinylLayers);
            break;
        case Kind::Body:
            parts(0x3ea45dd2, "VISUAL_PART_FRONT_BUMPER", PartCategory::FrontBumper);
            parts(0x0f456f53, "VISUAL_PART_REAR_BUMPER", PartCategory::RearBumper);
            parts(0x661de4f0, "VISUAL_PART_SIDE_SKIRT", PartCategory::Skirt);
            parts(0xc93b73fd, "VISUAL_PART_SPOILER", PartCategory::Spoiler);
            parts(0x0016bd49, "VISUAL_PART_HOOD", PartCategory::Hood);
            parts(0x90c81258, "VISUAL_PART_ROOF_SCOOP", PartCategory::Roof);
            break;
        case Kind::Accessories:
            parts(0x0019dd0f, "VISUAL_PART_NEON", PartCategory::Neon);
            parts(0x0483bc5b, "VISUAL_PART_HEAD_LIGHTS", PartCategory::Headlight);
            parts(0x3aa425f3, "VISUAL_PART_TAIL_LIGHTS", PartCategory::Brakelight);
            parts(0x3b3a1f8d, "VISUAL_PART_MUFFLERTIP", PartCategory::MufflerTip);
            parts(0x1b088f15, "VISUAL_PART_WINDOW_TINTING", PartCategory::WindowTint);
            break;
        case Kind::RimBrands:
            for (const CarPart* brand : shop_->rim_brands()) {
                Entry e{0, brand->name, "VISUAL_RIMS_BRAND_" + brand->name, Page{}};
                e.next.kind = Kind::Parts;
                e.next.category = PartCategory::Rims;
                e.next.brand = brand->part_hash;
                out.push_back(e);
            }
            break;
        case Kind::PaintMod:
            for (int a = 0; a < kPaintAreas; ++a) {
                if (!shop_->area_offered(PaintArea(a))) continue;
                page(kAreas[a].entry, kAreas[a].icon, Kind::Paint);
                out.back().next.area = PaintArea(a);
            }
            break;
        default:
            return livery_entries();
    }
    return out;
}

uint32_t GarageScreens::colour_group() const {
    const Page& p = pages_.back();
    if (p.vinyl_layer >= 0) return vinyl_colour_brand();
    const std::vector<uint32_t> groups = shop_->paint_groups(p.area);
    return groups[size_t(p.finish) % groups.size()];
}

const std::vector<ShopItem>& GarageScreens::items() const {
    if (items_valid_) return items_;
    items_.clear();
    items_valid_ = true;
    if (!shop_ || pages_.empty()) return items_;
    const Page& p = pages_.back();
    if (p.kind == Kind::Parts) {
        items_ = shop_->items(p.category, p.brand);
    } else if (p.kind == Kind::Paint) {
        // Felder nicht freier Stufen bleiben leer (0x4dbc70), der Zeiger kommt nicht hin.
        const uint8_t slot = p.vinyl_layer >= 0 ? vinyl_colour_slot(p.vinyl_layer, p.colour) : paint_slot(p.area);
        for (const ShopItem& i : shop_->colours(colour_group(), slot))
            if (!i.locked) items_.push_back(i);
    } else if (p.kind == Kind::VinylList) {
        items_ = livery().vinyls(p.group, p.vinyl_layer);
    }
    return items_;
}

size_t GarageScreens::count() const {
    if (kind() == Kind::VinylLayers) return kVinylMenuLayers;
    if (kind() == Kind::DecalBrands) return brands().size() + 1;
    return is_list(kind()) ? entries().size() : items().size();
}

const ShopItem* GarageScreens::selected() const {
    const Kind k = kind();
    if (pages_.empty() || (k != Kind::Parts && k != Kind::Paint && k != Kind::VinylList)) return nullptr;
    return pages_.back().index < items().size() ? &items()[pages_.back().index] : nullptr;
}

// Die Liste öffnet auf dem eingebauten Teil (0x507540 am Ende).
void GarageScreens::select_installed() {
    Page& p = pages_.back();
    p.index = 0;
    for (size_t i = 0; i < items().size(); ++i) {
        const ShopItem& item = items()[i];
        const bool here = p.kind == Kind::Paint && p.vinyl_layer >= 0 ? item.choice == p.picked[size_t(p.colour)]
                                                                      : shop_->is_installed(item);
        if (here) p.index = i;
    }
}

void GarageScreens::enter(Page page) {
    items_valid_ = false;
    if (page.kind == Kind::Trade) offers_ = trade_offers(*career_, *parts_, cars_, *ratings_);
    if (page.kind == Kind::Paint) {
        // Mit der Gruppe der eingebauten Farbe beginnen.
        const uint32_t paint = part_choice(shop_->installed(), paint_slot(page.area));
        const std::vector<uint32_t> groups =
            page.vinyl_layer >= 0 ? std::vector<uint32_t>() : shop_->paint_groups(page.area);
        for (size_t g = 0; g < groups.size(); ++g)
            for (const ShopItem& i : shop_->colours(groups[g], paint_slot(page.area)))
                if (i.choice == paint) page.finish = int(g);
    }
    pages_.push_back(page);
    if (page.kind == Kind::Parts || page.kind == Kind::Paint || page.kind == Kind::VinylList) select_installed();
}

void GarageScreens::move(int dx, int dy) {
    if (pages_.empty() || (dx == 0 && dy == 0)) return;
    if (kind() == Kind::VinylLayers) {
        livery_move(dx, dy);
        return;
    }
    if (trading()) {
        trade_move(dx);
        return;
    }
    const size_t n = count();
    if (n == 0) return;
    Page& p = pages_.back();
    if (p.kind == Kind::Paint && dy != 0) {
        const long to = long(p.index) + dy * 10;
        p.index = size_t(std::clamp(to, 0L, long(n) - 1));
        return;
    }
    p.index = (p.index + n + size_t(dx + dy < 0 ? -1 : 1)) % n;
}

GarageScreens::Result GarageScreens::extra() {
    if (!shop_ || pages_.empty()) return Result::Stay;
    Page& p = pages_.back();
    if (p.kind == Kind::Paint && p.vinyl_layer < 0) {
        p.finish = (p.finish + 1) % int(shop_->paint_groups(p.area).size());
        items_valid_ = false;
        select_installed();
    } else if (p.kind == Kind::DecalBrands) {
        p.black = !p.black;
    } else if (p.kind == Kind::VinylLayers) {
        const CarPart* vinyl = livery().layer_vinyl(int(p.index));
        if (!vinyl || vinyl_remap_colours(*vinyl) == 0) return Result::Stay;
        Page next;
        next.kind = Kind::Paint;
        next.vinyl_layer = int(p.index);
        next.colour_count = vinyl_remap_colours(*vinyl);
        for (int c = 0; c < 4; ++c)
            next.picked[size_t(c)] = part_choice(shop_->installed(), vinyl_colour_slot(next.vinyl_layer, c));
        enter(next);
        return Result::Changed;
    } else if (p.kind == Kind::Hub && !shop_->career_mode() && !shop_->installed().empty()) {
        career_->garage().rides[car()].clear();
        changed();
        log_line("Garage: %s zurück auf Serie", car().c_str());
    }
    return Result::Stay;
}

void GarageScreens::ask(Ask what, Dialog dialog) {
    asking_ = what;
    dialog_ = dialog;
}

void GarageScreens::notice(uint32_t message) {
    ask(Ask::None, Dialog{message, false});
}

void GarageScreens::changed() {
    save_ = true;
    items_valid_ = false;
}

GarageScreens::Result GarageScreens::accept() {
    if (!shop_ || pages_.empty()) return Result::Stay;
    switch (kind()) {
        case Kind::Parts:
            return accept_part();
        case Kind::Paint:
            return accept_colour();
        case Kind::VinylLayers:
            return accept_layer();
        case Kind::VinylList:
            return accept_vinyl();
        case Kind::DecalBrands:
            return accept_decal();
        case Kind::Trade:
        case Kind::TradeStats:
        case Kind::TradeConfirm:
            return accept_trade();
        default:
            break;
    }
    const std::vector<Entry> list = entries();
    if (pages_.back().index >= list.size()) return Result::Stay;
    return accept_entry(list[pages_.back().index]);
}

GarageScreens::Result GarageScreens::accept_part() {
    const ShopItem* item = selected();
    if (!item || item->locked || shop_->is_installed(*item)) return Result::Stay;
    // Eine Haube nimmt die Haubenaufkleber mit; erst fragen.
    if (item->slot == uint8_t(CarSlot::Hood) && item->choice && !hood_confirmed_ &&
        part_choice(shop_->installed(), uint8_t(CarSlot::DecalHood))) {
        ask(Ask::CustomHood, Dialog{kCustomHood, true});
        return Result::Stay;
    }
    // Rückfrage vor jedem Kauf, vorher die Prüfung auf das Bargeld (0x508620, 0x5089b0).
    if (item->price > 0) {
        const bool money = float(item->price) <= career_->cash();
        ask(money ? Ask::BuyPart : Ask::None, Dialog{money ? 0u : kTooExpensive, money});
        return Result::Stay;
    }
    install();
    return Result::Stay;
}

void GarageScreens::install() {
    const ShopItem* item = selected();
    if (!item) return;
    const std::string name = item->part->name;
    const int price = item->price;
    const Purchase r = shop_->install(*item);
    if (r != Purchase::Bought && r != Purchase::Installed) return;
    changed();
    log_line("Garage: %s %s %s%s, Bargeld %.0f", car().c_str(), name.c_str(),
             r == Purchase::Bought ? "gekauft für " : "eingebaut",
             r == Purchase::Bought ? std::to_string(price).c_str() : "", career_->cash());
}

// Die höchste Stufe unter den gewählten Farben, die noch gekauft werden muss, sonst 0.
int GarageScreens::colour_level_to_buy() const {
    const Page& p = pages_.back();
    const ShopItem* item = selected();
    int level = item && item->buy_level ? item->level : 0;
    if (p.vinyl_layer >= 0)
        for (const ShopItem& i : shop_->colours(vinyl_colour_brand(), 0))
            for (int c = 0; c < p.colour; ++c)
                if (i.buy_level && i.choice == p.picked[size_t(c)]) level = std::max(level, i.level);
    return level;
}

GarageScreens::Result GarageScreens::accept_colour() {
    Page& p = pages_.back();
    const ShopItem* item = selected();
    if (!item) return Result::Stay;
    if (p.vinyl_layer >= 0) {
        p.picked[size_t(p.colour)] = item->choice;
        // Erst alle Farben wählen, dann fragen (0x4dafa0).
        if (p.colour + 1 < p.colour_count) {
            ++p.colour;
            items_valid_ = false;
            select_installed();
            return Result::Stay;
        }
    } else if (!item->buy_level && shop_->is_installed(*item)) {
        return Result::Stay;
    }
    if (const int level = colour_level_to_buy())
        ask(Ask::BuyColours, Dialog{level == 2 ? kBuyLevel2 : kBuyLevel3, true});
    else
        ask(Ask::ApplyColours, Dialog{kApplyPaint, true});
    return Result::Stay;
}

void GarageScreens::apply_colours() {
    const Page& p = pages_.back();
    if (p.vinyl_layer >= 0) {
        for (int c = 0; c < p.colour_count; ++c)
            set_part_choice(shop_->choices(), vinyl_colour_slot(p.vinyl_layer, c), p.picked[size_t(c)]);
        log_line("Garage: %s Vinylfarben Ebene %d", car().c_str(), p.vinyl_layer + 1);
    } else {
        const ShopItem* item = selected();
        if (!item || shop_->install(*item) != Purchase::Installed) return;
        log_line("Garage: %s Farbe %s in Slot %d", car().c_str(), item->part->name.c_str(), int(item->slot));
    }
    changed();
}

std::optional<GarageScreens::Dialog> GarageScreens::take_dialog() {
    std::optional<Dialog> d = dialog_;
    dialog_.reset();
    return d;
}

void GarageScreens::cancel() {
    asking_ = Ask::None;
}

GarageScreens::Result GarageScreens::answer(bool yes) {
    const Ask what = asking_;
    asking_ = Ask::None;
    if (!shop_ || pages_.empty()) return Result::Stay;
    // Die Wahl zwischen zwei Knöpfen: ersetzen oder entfernen.
    if (what == Ask::ReplaceVinyl) {
        if (yes) {
            enter(asked_);
            return Result::Changed;
        }
        livery().remove_vinyl(asked_.vinyl_layer);
        changed();
        return Result::Stay;
    }
    if (!yes) return Result::Stay;
    switch (what) {
        case Ask::BuyPart:
            install();
            break;
        case Ask::CustomHood: {
            hood_confirmed_ = true;
            const Result r = accept_part();
            hood_confirmed_ = false;
            return r;
        }
        case Ask::BuyColours: {
            // Nur die Stufe wird gekauft; bei Vinyls baut das Spiel die Farben gleich ein, sonst zeigt es sie erst.
            const int level = colour_level_to_buy();
            for (int l = 2; l <= level; ++l)
                if (l == level || pages_.back().vinyl_layer >= 0) shop_->buy_colour_level(l);
            changed();
            log_line("Garage: Farbstufe %d gekauft", level);
            if (pages_.back().vinyl_layer >= 0) {
                apply_colours();
                return back();
            }
            break;
        }
        case Ask::ApplyColours:
            apply_colours();
            if (pages_.back().vinyl_layer >= 0) return pop_to(Kind::VinylLayers);
            break;
        case Ask::InstallVinyl: {
            const ShopItem* item = selected();
            if (!item || !livery().install_vinyl(*item, pages_.back().vinyl_layer)) break;
            log_line("Garage: %s Vinyl %s in Ebene %d", car().c_str(), item->part->name.c_str(),
                     pages_.back().vinyl_layer + 1);
            changed();
            return pop_to(Kind::VinylLayers);
        }
        case Ask::RemoveHood:
            livery().remove_hood();
            changed();
            return open_zone(asked_);
        case Ask::ClearZone:
            livery().clear_zone(asked_.zone);
            changed();
            return open_layout(asked_);
        case Ask::Decal: {
            const Page& p = pages_.back();
            const CarPart* decal = decal_at(p.index);
            livery().install_decal(p.zone, p.layout, p.place, decal);
            log_line("Garage: %s Aufkleber %s, Zone %d Platz %d", car().c_str(),
                     decal ? decal->name.c_str() : "entfernt", int(p.zone), p.place + 1);
            changed();
            break;
        }
        case Ask::ReplaceVinyl:
        case Ask::None:
            break;
    }
    return Result::Stay;
}

bool GarageScreens::take_save_request() {
    const bool r = save_;
    save_ = false;
    return r;
}

GarageScreens::Result GarageScreens::pop_to(Kind target) {
    while (pages_.size() > 1 && kind() != target) pages_.pop_back();
    items_valid_ = false;
    return Result::Changed;
}

GarageScreens::Result GarageScreens::back() {
    if (pages_.size() <= 1) {
        close();
        return Result::Leave;
    }
    Page& p = pages_.back();
    // From the new car back to the old one, same screen (0x509450).
    if (p.kind == Kind::TradeStats && p.index > 0) {
        p.index = 0;
        return Result::Stay;
    }
    // In den Vinylfarben erst zur vorigen Farbe (0x4dafa0).
    if (p.kind == Kind::Paint && p.vinyl_layer >= 0 && p.colour > 0) {
        --p.colour;
        items_valid_ = false;
        select_installed();
        return Result::Stay;
    }
    pages_.pop_back();  // die Vorschau verfällt (SyncActualToEditing 0x504890)
    items_valid_ = false;
    return Result::Changed;
}

CarPartChoices GarageScreens::preview() const {
    if (!shop_) return {};
    if (const TradeOffer* o = offer()) return o->parts;
    const Kind k = kind();
    if (k == Kind::VinylList || k == Kind::DecalBrands) return livery_preview();
    const ShopItem* item = selected();
    if (!item) return shop_->installed();
    if (k == Kind::Paint && pages_.back().vinyl_layer >= 0) {
        const Page& p = pages_.back();
        CarPartChoices out = shop_->installed();
        for (int c = 0; c < p.colour; ++c)
            set_part_choice(out, vinyl_colour_slot(p.vinyl_layer, c), p.picked[size_t(c)]);
        if (!item->buy_level) set_part_choice(out, item->slot, item->choice);
        return out;
    }
    return shop_->preview(*item);
}

GarageView GarageScreens::view() const {
    if (pages_.empty()) return GarageView::Orbit;
    Page p = pages_.back();
    // The category screen already looks at the highlighted category (GarageChooseVisualCategoryScreen 0x505f13).
    if (is_list(p.kind)) {
        const std::vector<Entry> list = entries();
        if (!list.empty()) p = list[std::min(p.index, list.size() - 1)].next;
    }
    if (p.kind == Kind::Paint) {
        if (p.vinyl_layer >= 0) return GarageView::Side;
        switch (p.area) {
            case PaintArea::Spoiler:
                return GarageView::Spoiler;
            case PaintArea::Muffler:
                return GarageView::Exhaust;
            case PaintArea::Engine:
                return GarageView::Hood;
            case PaintArea::Rims:
            case PaintArea::Calipers:
                return GarageView::Wheel;
            default:
                return GarageView::Orbit;
        }
    }
    if (p.kind == Kind::VinylList) return p.type == VinylType::Hood ? GarageView::Hood : GarageView::Side;
    if (p.kind == Kind::DecalLayout || p.kind == Kind::DecalPlace || p.kind == Kind::DecalBrands) {
        if (p.zone == DecalZone::Hood) return GarageView::Hood;
        if (p.zone == DecalZone::Windshield) return GarageView::Front;
        return p.zone == DecalZone::RearWindow ? GarageView::Rear : GarageView::Side;
    }
    if (p.kind != Kind::Parts) return GarageView::Orbit;
    switch (p.category) {
        case PartCategory::FrontBumper:
        case PartCategory::WindowTint:
            return GarageView::Front;
        case PartCategory::Hood:
            return GarageView::Hood;
        case PartCategory::Roof:
            return GarageView::Roof;
        case PartCategory::Headlight:
            return GarageView::Headlight;
        case PartCategory::RearBumper:
        case PartCategory::Brakelight:
            return GarageView::Rear;
        case PartCategory::Spoiler:
            return GarageView::Spoiler;
        case PartCategory::MufflerTip:
            return GarageView::Exhaust;
        case PartCategory::Rims:
            return GarageView::Wheel;
        default:
            return GarageView::Side;
    }
}

void GarageScreens::show_list(PackagePlayer& page, const LanguageTable& language) {
    const std::vector<Entry> list = entries();
    const size_t at = std::min(pages_.back().index, list.empty() ? 0 : list.size() - 1);
    std::vector<std::string> icons;
    icons.reserve(list.size());
    for (const Entry& e : list) icons.push_back(e.icon);
    show_event_thumbs(page, icons, at);
    std::u16string heading;
    if (!list.empty()) {
        const std::u16string* text = list[at].label ? language.find(list[at].label) : nullptr;
        heading = text ? *text : widen(list[at].name);
    }
    for (const char* n :
         {"GarageCategoryHeading", "VisualCategoryHeading", "PartsCategoryHeading", "AccessoryCategoryHeading",
          "BrandHeading", "GaragePaintModMenuHeading", "GarageVinylMenuHeading", "GarageDecalsHeading"})
        set_named_text(page, n, heading);
    show_named(page, "LockedIcon", !list.empty() && list[at].locked);
    // "Change to stock" gibt es nur in CUSTOMIZE RIDE (0x504be0).
    const bool stock = !shop_->career_mode() && !shop_->installed().empty();
    for (const char* n : {"Customize", "CustomizeButton"}) show_named(page, n, stock);
    set_named_text(page, "CustomizeButton", std::u16string(u"C"));
}

void GarageScreens::show_parts(PackagePlayer& page, const LanguageTable& language) {
    const Page& p = pages_.back();
    const ShopItem* item = selected();
    // Alle Teile einer Kategorie tragen dasselbe Symbol (Tabelle 0x706530); gezeigt werden die Nachbarn.
    std::vector<std::string> icons;
    size_t at = 0;
    if (p.index > 0) icons.push_back(p.icon), at = 1;
    icons.push_back(p.icon);
    if (p.index + 1 < items().size()) icons.push_back(p.icon);
    show_event_thumbs(page, icons, at);

    std::u16string heading;
    if (item)
        heading = widen(item->part->name) +
                  (shop_->is_installed(*item) ? u" (" + language_text(language, 0xed56be1f, u"INSTALLED") + u")" : u"");
    for (const char* n : {"PartsHeading", "RimHeading"}) set_named_text(page, n, heading);
    show_named(page, "LockedIcon", item && item->locked);
    const bool priced = item && item->price > 0;
    show_named(page, "PartsPriceGroup", priced);
    show_named(page, "PartsPrice", priced);
    if (priced) set_named_text(page, "PartsPrice", u"Price: " + money(item->price));
}

void GarageScreens::show_paint(PackagePlayer& page, const LanguageTable& language) {
    const Page& p = pages_.back();
    for (const char* n : {"DEBUG_STRING", "DebugPaintDisplayName"}) show_named(page, n, false);
    const bool vinyl = p.vinyl_layer >= 0;
    for (const char* n : {"VinylLayerString", "VinylLayerBox", "VinylThumbBox", "VinylThumb"})
        show_named(page, n, vinyl);
    if (vinyl) set_named_text(page, "VinylLayerString", "Layer " + std::to_string(p.vinyl_layer + 1));
    auto text = [&](const char* object, uint32_t label) {
        if (const std::u16string* s = language.find(label)) set_named_text(page, object, *s);
    };
    const uint32_t group = colour_group();
    text("ColorCategoryHeader", group_text(group));
    text("BaseColour", vinyl ? kVinylColourHeading + uint32_t(p.colour) : kAreas[int(p.area)].heading);
    // Wechsel der Farbgruppe nur, wenn es mehrere gibt.
    const bool switchable = !vinyl && shop_->paint_groups(p.area).size() > 1;
    set_named_text(page, "ConduitMdITC_TT14i", std::string("C"));
    show_named(page, "ConduitMdITC_TT14i", switchable);
    for (const char* n : {"Materialpick_Arrow_R", "Materialpick_Arrow_L(95)"}) show_named(page, n, switchable);
    show_named(page, "ConduitMdITC_TT14i(76)", false);

    std::array<int, 4> used{};
    std::vector<bool> shown(kColourFields + 1, false);
    for (size_t i = 0; i < items().size(); ++i) {
        const ShopItem& item = items()[i];
        const int level = std::clamp(item.level, 1, 3);
        const int field = first_field(level) + used[size_t(level)]++;
        const int o = find_named(page, "ColorElement_" + std::to_string(field));
        if (o < 0 || field > kColourFields) continue;
        shown[size_t(field)] = true;
        // Die Pakettextur ist halbgrau (White16x16 = 0x80), deshalb die doppelte Farbe.
        const uint32_t r = item.part->attribute_or(car_attr::Red, 0), g = item.part->attribute_or(car_attr::Green, 0),
                       b = item.part->attribute_or(car_attr::Blue, 0);
        const int red = int(std::min(255u, r * 2)), green = int(std::min(255u, g * 2)),
                  blue = int(std::min(255u, b * 2));
        page.set_color(o, red, green, blue);
        if (i == p.index) {
            // Rahmen "Cursor" auf das Feld, die Farbe auch in die große Anzeige.
            const ObjectData& d = page.state(size_t(o)).data;
            const int cursor = find_named(page, "Cursor");
            if (cursor >= 0)
                page.place(cursor, d.f(data_offset::Position), d.f(data_offset::Position + 1), 16, 16, 255);
            page.set_color(find_named(page, "CurrentColor"), red, green, blue);
        }
        page.set_visible(o, true);
    }
    for (int f = 1; f <= kColourFields; ++f)
        if (!shown[size_t(f)]) show_named(page, "ColorElement_" + std::to_string(f), false);
    // Schloss über Stufe 2 und 3, solange sie nicht gekauft sind; der Preis nur an der markierten Stufe (0x4dbf90).
    const ShopItem* item = selected();
    for (int level = 1; level <= 3; ++level) {
        const std::string n = std::to_string(level);
        const bool priced = item && item->buy_level && item->level == level;
        show_named(page, "Price_" + n, priced);
        if (priced) set_named_text(page, "Price_" + n, money(item->tag));
        show_named(page, level == 1 ? "PriceBack_01" : "Priceback_0" + n, priced);
        if (level > 1) show_named(page, "Level" + n + "Locks", !shop_->colour_level_bought(level));
    }
}

// DisplayReputation 0x4b0fd0: Stern i leuchtet ab i Sternen, "Rep_X<i>" markiert den Faktor der Style-Punkte, die zehn
// Balken zeigen den Weg zum nächsten Stern. Gezeigt wird die Wertung mit dem markierten Teil; das Spiel wechselt
// zwischen eingebaut und Vorschau und vergrößert den obersten Stern (beides nicht nachgebaut).
void GarageScreens::show_reputation(PackagePlayer& back) const {
    const float stars = car_reputation(*parts_, career_->prices(), preview());
    const auto paint = [&](const std::string& name, bool lit) {
        const int o = find_named(back, name);
        if (o < 0) return;
        if (lit)
            back.set_color(o, 0xb7, 0xbf, 0x00);
        else
            back.set_color(o, 0x00, 0x80, 0xc0);
    };
    for (int i = 1; i <= 5; ++i) {
        paint("rep_star_" + std::to_string(i), stars >= float(i));
        paint("Rep_X" + std::to_string(i), stars >= float(i) && stars < float(i + 1));
    }
    const float fraction = stars < 5.0f ? stars - float(int(stars)) : 0.0f;
    for (int k = 0; k < 10; ++k) paint("RepFillMeter_bar0" + std::to_string(k), fraction >= 0.15f + 0.1f * float(k));
}

void GarageScreens::show(PackagePlayer& page, PackagePlayer* bar, PackagePlayer* back, const LanguageTable& language) {
    if (!shop_ || pages_.empty()) return;
    // Hilfe-Knöpfe ohne Ziel. MU_Garage hat vier lose Balken "TopMenu(n)" mitten im Bild, die erst der Spielcode
    // bewegt; ohne ihn lägen sie über dem Auto.
    for (const char* n : {"HelpIcon", "font_arial", "TopMenu(11", "TopMenu(72)"})
        if (kind() != Kind::VinylLayers) hide_prefixed(page, n);
    if (bar)
        for (const char* n : {"UpgradeLevelIcon", "Unlocked_Icon"}) show_named(*bar, n, false);
    if (back) {
        // Wertebalken rechnet der Nachbau nicht.
        for (const char* n : {"Acceleration", "TopSpeed", "Handling", "ACCEL_BAR", "TOP_SPEED_BAR", "HANDLING_BAR",
                              "AccelHypo", "TopSpeedHypo", "HandlingHypo", "BACK_BAR"})
            hide_prefixed(*back, n);
        // Rufsterne nur in der Karriere (0x4b0665).
        if (shop_->career_mode())
            show_reputation(*back);
        else
            for (const char* n : {"rep_star", "RepFillMeter", "repBar"}) hide_prefixed(*back, n);
        const std::string& maker = trading() ? offer()->car.maker : shop_->car().maker;
        const std::u16string name = widen(maker.empty() ? car() : maker + " " + car());
        set_named_text(*back, "PlayerName_P1", name);
        show_named(*back, "cashola", shop_->career_mode());
        std::u16string bank = language_text(language, 0x0013c45e, u"Bank: %s");
        if (const size_t slot = bank.find(u"%s"); slot != std::u16string::npos)
            bank.replace(slot, 2, money(int(career_->cash())));
        set_named_text(*back, "cashola", bank);
    }
    switch (kind()) {
        case Kind::Parts:
            show_parts(page, language);
            break;
        case Kind::Paint:
            show_paint(page, language);
            break;
        case Kind::VinylLayers:
            show_layers(page, language);
            break;
        case Kind::VinylList:
            show_vinyls(page);
            break;
        case Kind::DecalBrands:
            show_decals(page, language);
            break;
        case Kind::Trade:
        case Kind::TradeStats:
        case Kind::TradeConfirm:
            show_trade(page, language);
            break;
        default:
            show_list(page, language);
            break;
    }
}

}  // namespace nfsu::frontend
