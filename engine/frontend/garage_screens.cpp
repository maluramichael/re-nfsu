#include "frontend/garage_screens.h"

#include <algorithm>

#include "core/log.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/icon_row.h"
#include "game/car_reputation.h"

namespace nfsu::frontend {
namespace {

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

// Je Bereich (PaintArea): Eintrag im Lackmenü (0x50c0f0).
struct AreaText {
    uint32_t entry;
    const char* icon;
};
constexpr AreaText kAreas[kPaintAreas] = {
    {0xa3b76154, "PAINT_MOD_BASE"},
    {0xd223f84a, "PAINT_MOD_PART_RIMS"},
    {0xa8d7e6ed, "PAINT_MOD_PART_SPOILER"},
    {0x4e875a92, "PAINT_MOD_PART_ENGINE_ACCENT"},
    {0x87b7eb73, "PAINT_MOD_PART_BRAKE_CALIPERS"},
    {0xa6343aec, "PAINT_MOD_PART_MUFFLER_TIP"},
};
}  // namespace

void GarageScreens::set_data(std::shared_ptr<const CarPartDatabase> parts, std::vector<CarTypeInfo> cars,
                             std::vector<StyleReward> rewards) {
    parts_ = std::move(parts);
    cars_ = std::move(cars);
    rewards_ = std::move(rewards);
}

bool GarageScreens::open(Career& career, const std::string& car, bool career_mode) {
    close();
    shop_ = make_shop(career, car, career_mode);
    if (!shop_) return false;
    career_ = &career;
    pages_ = {Page{}};
    return true;
}

std::unique_ptr<PartsShop> GarageScreens::make_shop(Career& career, const std::string& car, bool career_mode) const {
    const auto it = std::find_if(cars_.begin(), cars_.end(), [&](const CarTypeInfo& c) { return c.name == car; });
    if (!parts_ || it == cars_.end()) return nullptr;
    return std::make_unique<PartsShop>(*parts_, *it, career, career_mode);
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
    if (kind() == Kind::Presets) return preset() ? preset()->car : none;  // an empty slot shows no car (0x4e7d55)
    return shop_ ? shop_->car().name : none;
}

const std::string& GarageScreens::rated_car() const {
    return shop_ && kind() == Kind::TradeStats && pages_.back().index == 0 ? shop_->car().name : car();
}

bool GarageScreens::offers_upgrade(int path, int level) const {
    return level == 0 || !shop_ || career_->finished() || career_->upgrade_bought(path, level) ||
           career_->cheats().performance_level(level);  // 0x50ab00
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
        case Kind::Presets:
            return "MU_GaragePresets.fng";
    }
    return "MU_Garage.fng";
}

bool GarageScreens::own_bar() const {
    return kind() == Kind::Paint || kind() == Kind::VinylLayers || kind() == Kind::TradeStats ||
           kind() == Kind::TradeConfirm;
}

bool GarageScreens::is_list(Kind k) const {
    return k != Kind::Parts && k != Kind::Paint && k != Kind::VinylLayers && k != Kind::VinylList &&
           k != Kind::DecalBrands && k != Kind::Trade && k != Kind::TradeStats && k != Kind::TradeConfirm &&
           k != Kind::Presets;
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
            // In every mode and never locked (0x504dcb).
            page(kPerformance, "BROWSER_PERFORMANCE", Kind::Hub);
            out.back().performance = true;
            if (shop_->career_mode()) {
                if (ratings_) page(kTradeIn, "BROWSER_TRADE_IN", Kind::Trade);
                break;
            }
            add_preset_entries(out);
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
            // The wide body from Samantha, once it is owned. While it is on the car, bumpers and skirts are locked
            // (0x506db0, 0x506f30).
            if (shop_->wide_body_owned()) parts(0x0b4e4315, "VISUAL_PART_WIDE_BODY_KIT", PartCategory::WideBody);
            for (size_t i = 0; i < 3; ++i) out[i].locked = shop_->wide_body_installed();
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
    if (kind() == Kind::Presets) return kPresetSlots;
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
    if (p.kind == Kind::Paint) {
        move_colour(dx, dy);
        return;
    }
    // The lists of the garage stop at both ends (0x506e10, 0x5125f0 and the like of every screen).
    const long to = long(p.index) + (dx + dy < 0 ? -1 : 1);
    p.index = size_t(std::clamp(to, 0L, long(n) - 1));
}

void GarageScreens::step_finish(int step) {
    Page& p = pages_.back();
    const int n = int(shop_->paint_groups(p.area).size());
    p.finish = (p.finish + step + n) % n;
    items_valid_ = false;
    select_installed();
}

bool GarageScreens::has_extra() const {
    if (!shop_ || pages_.empty()) return false;
    const Page& p = pages_.back();
    if (p.kind == Kind::Hub) return !shop_->career_mode();
    // "Remove Decal" has no colour (0x512690, 0x512900).
    if (p.kind == Kind::DecalBrands) return decal_at(p.index) != nullptr;
    return p.kind == Kind::VinylLayers || (p.kind == Kind::Paint && p.vinyl_layer < 0);
}

// Lists: arrows and the selected picture, as everywhere (0x4f7d30).
GarageScreens::Click GarageScreens::point(const MenuMouse& mouse, const PackagePlayer& page) {
    Click c;
    if (!shop_ || pages_.empty()) return c;
    Page& p = pages_.back();
    if (p.kind == Kind::TradeConfirm) {
        for (size_t i = 0; i < 2; ++i) {
            if (!mouse.over(page, i == 0 ? "button1" : "button2")) continue;
            c.changed = p.index != i;
            p.index = i;
            if (mouse.clicked()) c.key = MenuKey::Accept;
        }
        return c;
    }
    if (!mouse.clicked()) return c;
    if (p.kind == Kind::Paint) return point_paint(mouse, page);
    if (p.kind == Kind::VinylLayers) {
        if (mouse.over(page, "mouse_over_L_02")) c.key = MenuKey::Up;
        if (mouse.over(page, "mouse_over_R_02")) c.key = MenuKey::Down;
        if (mouse.over(page, "COLOUR_VINYL_BUTTON")) c.key = MenuKey::Customize;
        if (!c.key) c.key = mouse.arrow(page);
        for (int layer = 0; layer < kVinylMenuLayers && !c.key; ++layer) {
            if (!mouse.over(page, "Vinyl_Thumb_" + std::to_string(layer + 1))) continue;
            c.changed = size_t(layer) != p.index;
            p.index = size_t(layer);
            if (!c.changed) c.key = MenuKey::Accept;
            break;
        }
        return c;
    }
    c.key = mouse.arrow(page);
    if (!c.key && mouse.over(page, "mouse_over_select")) c.key = MenuKey::Accept;
    return c;
}

GarageScreens::Result GarageScreens::extra() {
    if (!shop_ || pages_.empty()) return Result::Stay;
    Page& p = pages_.back();
    if (p.kind == Kind::Paint && p.vinyl_layer < 0) {
        step_finish(1);
    } else if (p.kind == Kind::DecalBrands) {
        const DecalBrand* b = brand_at(p.index);
        if (b && p.black_brands.erase(b->brand) == 0) p.black_brands.insert(b->brand);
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
    } else if (p.kind == Kind::Hub && !shop_->career_mode()) {
        const bool had_brand = career_->garage().turbo_brands.erase(car()) > 0;  // 0x57d183
        if (had_brand || !shop_->installed().empty()) {
            career_->garage().rides[car()].clear();
            changed();
        }
        log_line("Garage: %s back to stock", car().c_str());
        return Result::Stock;  // the performance parts go as well (0x4acb90, 0x4ac7fa)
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
        case Kind::Presets:
            return accept_preset();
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
        ask(money ? Ask::BuyPart : Ask::None,
            Dialog{money ? question_text::kInstallPart : refusal_text::kTooExpensive, money});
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
            return back();  // the original leaves the page (0x512900, then 0x507020 as for the Back key)
        }
        case Ask::StorePreset:
            store_preset();
            break;
        case Ask::RestorePreset:
            return restore_preset();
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
    if (k == Kind::Presets) return preset() ? preset()->parts : CarPartChoices();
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

bool GarageScreens::choosing_rims() const {
    if (pages_.empty()) return false;
    const Page& p = pages_.back();
    return p.kind == Kind::RimBrands || (p.kind == Kind::Parts && p.category == PartCategory::Rims) ||
           (p.kind == Kind::Paint && p.vinyl_layer < 0 && p.area == PaintArea::Rims);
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
    // Alle Teile einer Kategorie tragen dasselbe Symbol (Tabelle 0x706530).
    show_event_thumbs(page, std::vector<std::string>(items().size(), p.icon), p.index);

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

void GarageScreens::show(PackagePlayer& page, PackagePlayer* bar, PackagePlayer* back, const LanguageTable& language) {
    if (!shop_ || pages_.empty()) return;
    // Hilfe-Knöpfe ohne Ziel. MU_Garage hat vier lose Balken "TopMenu(n)" mitten im Bild, die erst der Spielcode
    // bewegt; ohne ihn lägen sie über dem Auto.
    for (const char* n : {"HelpIcon", "font_arial", "TopMenu(11", "TopMenu(72)"})
        if (kind() != Kind::VinylLayers) hide_prefixed(page, n);
    show_frame(bar, back, language);
    if (bar) show_marks(*bar);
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
        case Kind::Presets:
            show_presets(page, language);
            break;
        default:
            show_list(page, language);
            break;
    }
}

}  // namespace nfsu::frontend
