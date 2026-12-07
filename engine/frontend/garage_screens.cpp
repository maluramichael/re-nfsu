#include "frontend/garage_screens.h"

#include <algorithm>

#include "core/log.h"
#include "frontend/career_map.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

// "Your bankroll is too low to buy this part" (GaragePartsBrowser::IsBuyingPart 0x508620).
constexpr uint32_t kTooExpensive = 0x2c0344a3;
// Sprachtexte der Auswahlseiten (Konstruktoren 0x504be0, 0x505780, 0x506210, 0x512d10).
constexpr uint32_t kVisual = 0x80f95bd3;
constexpr uint32_t kPerformance = 0x02d0e7f1;
constexpr uint32_t kBody = 0x001371ad;
constexpr uint32_t kRims = 0x001c1f5a;
constexpr uint32_t kAccessories = 0xa12c3d13;
constexpr uint32_t kPaint = 0x0377653b;

constexpr int kColourFields = 60;  // ColorElement_1..60 in PC_ColorPicker

// Reihenfolge und Zeilen der Lackwahl: Stufe 1 hat eine Zehnerreihe, Stufe 2 zwei, Stufe 3 drei.
int first_field(int level) {
    return level <= 1 ? 1 : level == 2 ? 11 : 31;
}

}  // namespace

void GarageScreens::set_data(std::shared_ptr<const CarPartDatabase> parts, std::vector<CarTypeInfo> cars) {
    parts_ = std::move(parts);
    cars_ = std::move(cars);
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
    items_valid_ = false;
    dialog_.reset();
    asking_ = false;
}

const std::string& GarageScreens::car() const {
    static const std::string none;
    return shop_ ? shop_->car().name : none;
}

const char* GarageScreens::package() const {
    switch (pages_.empty() ? Kind::Hub : pages_.back().kind) {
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
        case Kind::Paint:
            return "PC_ColorPicker.fng";
    }
    return "MU_Garage.fng";
}

std::vector<GarageScreens::Entry> GarageScreens::entries() const {
    std::vector<Entry> out;
    if (!shop_ || pages_.empty()) return out;
    auto page = [&](uint32_t label, const char* icon, Kind kind) {
        Entry e{label, {}, icon, Page{}};
        e.next.kind = kind;
        out.push_back(e);
    };
    auto parts = [&](uint32_t label, const char* icon, PartCategory category) {
        page(label, icon, Kind::Parts);
        out.back().next.category = category;
    };
    switch (pages_.back().kind) {
        case Kind::Hub:
            page(kVisual, "BROWSER_VISUAL", Kind::Visual);
            if (shop_->career_mode()) {
                page(kPerformance, "BROWSER_PERFORMANCE", Kind::Hub);
                out.back().performance = true;
            }
            break;
        case Kind::Visual:
            page(kBody, "VISUAL_PART_BODY", Kind::Body);
            page(kRims, "VISUAL_PART_RIMS", Kind::RimBrands);
            page(kAccessories, "VISUAL_PART_ACCESSORIES", Kind::Accessories);
            page(kPaint, "VISUAL_PART_PAINT", Kind::Paint);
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
        default:
            break;
    }
    return out;
}

const std::vector<ShopItem>& GarageScreens::items() const {
    if (!items_valid_) {
        items_.clear();
        if (shop_ && !pages_.empty()) {
            const Page& p = pages_.back();
            if (p.kind == Kind::Parts) items_ = shop_->items(p.category, p.brand);
            if (p.kind == Kind::Paint) items_ = shop_->items(PartCategory::Paint, paint_finish(p.finish));
        }
        items_valid_ = true;
    }
    return items_;
}

size_t GarageScreens::count() const {
    const Kind kind = pages_.empty() ? Kind::Hub : pages_.back().kind;
    return kind == Kind::Parts || kind == Kind::Paint ? items().size() : entries().size();
}

const ShopItem* GarageScreens::selected() const {
    if (pages_.empty() || (pages_.back().kind != Kind::Parts && pages_.back().kind != Kind::Paint)) return nullptr;
    return pages_.back().index < items().size() ? &items()[pages_.back().index] : nullptr;
}

// Die Liste öffnet auf dem eingebauten Teil (0x507540 am Ende).
void GarageScreens::select_installed() {
    Page& p = pages_.back();
    p.index = 0;
    for (size_t i = 0; i < items().size(); ++i)
        if (shop_->is_installed(items()[i])) p.index = i;
}

void GarageScreens::enter(Page page) {
    if (page.kind == Kind::Paint) {
        // Mit der Lackart des eingebauten Lacks beginnen.
        const uint32_t paint = part_choice(shop_->installed(), uint8_t(CarSlot::BasePaint));
        for (int f = 0; f < kPaintFinishes; ++f)
            for (const ShopItem& i : shop_->items(PartCategory::Paint, paint_finish(f)))
                if (i.choice == paint) page.finish = f;
    }
    pages_.push_back(page);
    items_valid_ = false;
    if (page.kind == Kind::Parts || page.kind == Kind::Paint) select_installed();
}

void GarageScreens::move(int dx, int dy) {
    const size_t n = count();
    if (n == 0 || (dx == 0 && dy == 0)) return;
    Page& p = pages_.back();
    if (p.kind == Kind::Paint && dy != 0) {
        const long to = long(p.index) + dy * 10;
        p.index = size_t(std::clamp(to, 0L, long(n) - 1));
        return;
    }
    p.index = (p.index + n + size_t(dx + dy < 0 ? -1 : 1)) % n;
}

void GarageScreens::extra() {
    if (!shop_ || pages_.empty()) return;
    Page& p = pages_.back();
    if (p.kind == Kind::Paint) {
        p.finish = (p.finish + 1) % kPaintFinishes;
        items_valid_ = false;
        select_installed();
    } else if (p.kind == Kind::Hub && !shop_->career_mode() && !shop_->installed().empty()) {
        career_->garage().rides[car()].clear();
        save_ = true;
        log_line("Garage: %s zurück auf Serie", car().c_str());
    }
}

GarageScreens::Result GarageScreens::accept() {
    if (!shop_ || pages_.empty()) return Result::Stay;
    const Page& p = pages_.back();
    if (p.kind != Kind::Parts && p.kind != Kind::Paint) {
        const std::vector<Entry> list = entries();
        if (p.index >= list.size()) return Result::Stay;
        if (list[p.index].performance) return Result::Performance;
        Page next = list[p.index].next;
        next.icon = list[p.index].icon;
        enter(next);
        return Result::Changed;
    }
    const ShopItem* item = selected();
    if (!item || item->locked || shop_->is_installed(*item)) return Result::Stay;
    // Rückfrage vor jedem Kauf, vorher die Prüfung auf das Bargeld (0x508620, 0x5089b0).
    if (item->price > 0) {
        asking_ = float(item->price) <= career_->cash();
        dialog_ = Dialog{asking_ ? 0u : kTooExpensive, asking_};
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
    save_ = true;
    items_valid_ = false;
    log_line("Garage: %s %s %s%s, Bargeld %.0f", car().c_str(), name.c_str(),
             r == Purchase::Bought ? "gekauft für " : "eingebaut",
             r == Purchase::Bought ? std::to_string(price).c_str() : "", career_->cash());
}

std::optional<GarageScreens::Dialog> GarageScreens::take_dialog() {
    std::optional<Dialog> d = dialog_;
    dialog_.reset();
    return d;
}

void GarageScreens::answer(bool yes) {
    if (asking_ && yes) install();
    asking_ = false;
}

bool GarageScreens::take_save_request() {
    const bool r = save_;
    save_ = false;
    return r;
}

GarageScreens::Result GarageScreens::back() {
    if (pages_.size() <= 1) {
        close();
        return Result::Leave;
    }
    pages_.pop_back();  // die Vorschau verfällt (SyncActualToEditing 0x504890)
    items_valid_ = false;
    return Result::Changed;
}

CarPartChoices GarageScreens::preview() const {
    if (!shop_) return {};
    const ShopItem* item = selected();
    return item ? shop_->preview(*item) : shop_->installed();
}

GarageView GarageScreens::view() const {
    if (pages_.empty() || pages_.back().kind != Kind::Parts) return GarageView::Orbit;
    switch (pages_.back().category) {
        case PartCategory::FrontBumper:
        case PartCategory::Hood:
        case PartCategory::Roof:
        case PartCategory::Headlight:
        case PartCategory::WindowTint:
            return GarageView::Front;
        case PartCategory::RearBumper:
        case PartCategory::Spoiler:
        case PartCategory::Brakelight:
        case PartCategory::MufflerTip:
            return GarageView::Rear;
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
    for (const char* n : {"GarageCategoryHeading", "VisualCategoryHeading", "PartsCategoryHeading",
                          "AccessoryCategoryHeading", "BrandHeading"})
        set_named_text(page, n, heading);
    show_named(page, "LockedIcon", false);
    // "Change to stock" gibt es nur in CUSTOMIZE RIDE (0x504be0).
    const bool stock = !shop_->career_mode() && !shop_->installed().empty();
    for (const char* n : {"Customize", "CustomizeButton"}) show_named(page, n, stock);
    set_named_text(page, "CustomizeButton", std::u16string(u"C"));
}

void GarageScreens::show_parts(PackagePlayer& page) {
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
    if (item) heading = widen(item->part->name) + (shop_->is_installed(*item) ? u" (INSTALLED)" : u"");
    for (const char* n : {"PartsHeading", "RimHeading"}) set_named_text(page, n, heading);
    show_named(page, "LockedIcon", item && item->locked);
    const bool priced = item && item->price > 0;
    show_named(page, "PartsPriceGroup", priced);
    show_named(page, "PartsPrice", priced);
    if (priced) set_named_text(page, "PartsPrice", u"Price: " + money(item->price));
}

void GarageScreens::show_paint(PackagePlayer& page) {
    const Page& p = pages_.back();
    for (const char* n : {"VinylLayerString", "VinylLayerBox", "VinylThumbBox", "VinylThumb", "DEBUG_STRING"})
        show_named(page, n, false);
    static const char* const kFinish[kPaintFinishes] = {"GLOSS", "METALLIC", "PEARL"};
    set_named_text(page, "ColorCategoryHeader", std::string(kFinish[p.finish]));
    set_named_text(page, "ConduitMdITC_TT14i", std::string("C"));
    show_named(page, "ConduitMdITC_TT14i(76)", false);

    std::vector<int> used(4, 0);  // belegte Felder je Stufe
    std::vector<bool> locked(4, false);
    std::vector<int> price(4, 0);
    std::vector<bool> shown(kColourFields + 1, false);
    for (size_t i = 0; i < items().size(); ++i) {
        const ShopItem& item = items()[i];
        const int level = std::clamp(item.level, 1, 3);
        const int field = first_field(level) + used[size_t(level)]++;
        locked[size_t(level)] = locked[size_t(level)] || item.locked;
        price[size_t(level)] = std::max(price[size_t(level)], item.price);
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
    for (int level = 1; level <= 3; ++level) {
        const std::string n = std::to_string(level);
        show_named(page, "Price_" + n, price[size_t(level)] > 0);
        if (price[size_t(level)] > 0) set_named_text(page, "Price_" + n, money(price[size_t(level)]));
        show_named(page, level == 1 ? "PriceBack_01" : "Priceback_0" + n, price[size_t(level)] > 0);
        if (level > 1) show_named(page, "Level" + n + "Locks", locked[size_t(level)]);
    }
    // Das Paket nennt das Textfeld "Debug"; hier steht der Zustand der markierten Farbe.
    const ShopItem* item = selected();
    const std::u16string state = !item                        ? u""
                                 : shop_->is_installed(*item) ? u"INSTALLED"
                                 : item->locked               ? u"LOCKED"
                                                              : u"";
    set_named_text(page, "DebugPaintDisplayName", state);
}

void GarageScreens::show(PackagePlayer& page, PackagePlayer* bar, PackagePlayer* back, const LanguageTable& language) {
    if (!shop_ || pages_.empty()) return;
    // Hilfe-Knöpfe ohne Ziel. MU_Garage hat vier lose Balken "TopMenu(n)" mitten im Bild, die erst der Spielcode
    // bewegt; ohne ihn lägen sie über dem Auto.
    for (const char* n : {"HelpIcon", "font_arial", "TopMenu(11", "TopMenu(72)"}) hide_prefixed(page, n);
    if (bar)
        for (const char* n : {"UpgradeLevelIcon", "Unlocked_Icon"}) show_named(*bar, n, false);
    if (back) {
        // Wertebalken und Rufsterne rechnet der Nachbau nicht.
        for (const char* n :
             {"Acceleration", "TopSpeed", "Handling", "ACCEL_BAR", "TOP_SPEED_BAR", "HANDLING_BAR", "AccelHypo",
              "TopSpeedHypo", "HandlingHypo", "BACK_BAR", "rep_star", "RepFillMeter", "repBar"})
            hide_prefixed(*back, n);
        const std::u16string name = widen(shop_->car().maker.empty() ? car() : shop_->car().maker + " " + car());
        set_named_text(*back, "PlayerName_P1", name);
        show_named(*back, "cashola", shop_->career_mode());
        set_named_text(*back, "cashola", u"Bank: " + money(int(career_->cash())));
    }
    const Kind kind = pages_.back().kind;
    if (kind == Kind::Parts)
        show_parts(page);
    else if (kind == Kind::Paint)
        show_paint(page);
    else
        show_list(page, language);
}

}  // namespace nfsu::frontend
