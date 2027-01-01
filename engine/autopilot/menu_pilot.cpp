#include "autopilot/menu_pilot.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/hash.h"
#include "core/log.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/tuning_rows.h"

namespace nfsu::autopilot {

using frontend::MenuKey;
using frontend::Screen;

namespace {

// Die Seiten VISUAL > BODY und VISUAL > ACCESSORIES in der Reihenfolge ihrer Einträge (frontend/garage_screens).
constexpr PartCategory kBody[] = {PartCategory::FrontBumper, PartCategory::RearBumper, PartCategory::Skirt,
                                  PartCategory::Spoiler,     PartCategory::Hood,       PartCategory::Roof};
constexpr PartCategory kAccessories[] = {PartCategory::Neon, PartCategory::Headlight, PartCategory::Brakelight,
                                         PartCategory::MufflerTip, PartCategory::WindowTint};
constexpr size_t kVisualBody = 0, kVisualRims = 1, kVisualAccessories = 2;  // Einträge der Seite VISUAL
constexpr int kRimScroll = 60;  // so viele Felgen je Marke ansehen, dann die nächste Marke
constexpr size_t kRimBrandTries = 24;
// The car per kind of race (NFS-6483, measured with tests/test_pilot_event.cpp without the over-car): the MIATA wins
// the drag events the GOLF loses, the GOLF does all the others.
constexpr const char* kDragCar = "MIATA";
constexpr const char* kRoadCar = "GOLF";
constexpr uint32_t kDragMode = 1;     // CareerEvent::mode
constexpr size_t kGarageTradeIn = 2;  // entry of the garage hub
constexpr int kCarScroll = 40;        // more cars than any list of the game has

// Stufe des eingebauten Teils im Slot, 0 = Serie.
int installed_level(const Career& career, const CarPartDatabase& parts, uint8_t slot) {
    const uint32_t hash = part_choice(career.garage().career, slot);
    if (!hash) return 0;
    for (const CarPart& p : parts.parts())
        if (p.slot == slot && p.part_hash == hash) return p.level;
    return 0;
}

// The lists of the garage stop at both ends: the key that leads from the entry to the wanted one.
MenuKey towards(size_t index, size_t want) {
    return index == want ? MenuKey::Accept : index < want ? MenuKey::Right : MenuKey::Left;
}

// Führt die Teile-Datenbank für dieses Auto ein Teil der Kategorie in der Stufe?
bool offered(const CarPartDatabase& parts, const std::string& car, PartCategory category, int level) {
    const uint8_t slot = category_slot(category);
    const uint32_t mine = string_hash(car);
    const bool shared = category == PartCategory::Neon || category == PartCategory::WindowTint;
    for (const CarPart& p : parts.parts())
        if (p.slot == slot && p.level == level &&
            (shared || p.car_hash == mine || (category == PartCategory::Rims && p.car_hash == string_hash("WHEELS")) ||
             (category == PartCategory::MufflerTip && p.car_hash == string_hash("EXHAUST"))))
            return true;
    return false;
}

}  // namespace

int wanted_stars(const Career& career) {
    int wanted = 0;
    for (const uint32_t id : career.open_events()) {
        if (career.entry_lock(id) != EntryLock::Stars) continue;
        const int stars = int(career.event(id)->required_stars);
        if (wanted == 0 || stars < wanted) wanted = stars;
    }
    return wanted;
}

std::optional<Styling> wanted_styling(const Career& career, const CarPartDatabase* parts) {
    if (!parts || !wanted_stars(career)) return std::nullopt;
    std::optional<Styling> best;
    float best_value = 0;
    const bool wide = part_choice(career.garage().career, uint8_t(CarSlot::WideBody)) != 0;
    auto consider = [&](PartCategory category) {
        const uint8_t slot = category_slot(category);
        // A wide body closes the pages of the parts it replaces.
        if (wide && (category == PartCategory::FrontBumper || category == PartCategory::RearBumper ||
                     category == PartCategory::Skirt))
            return;
        const int row = visual_price_row(slot);
        if (row < 0) return;
        const int has = installed_level(career, *parts, slot);
        for (const UpgradePrice& price : career.prices()) {
            if (price.category != uint32_t(row)) continue;
            for (int level = has + 1; level <= 3; ++level) {
                const int cost = career.part_price(row, level);
                const int gain = price.points[size_t(level - 1)] - (has ? price.points[size_t(has - 1)] : 0);
                if (gain <= 0 || !career.part_unlocked(row, level) || career.cash() < float(cost) ||
                    !offered(*parts, career.car(), category, level))
                    continue;
                const float value = float(gain) / float(cost + 1);
                if (value > best_value) best_value = value, best = Styling{category, level};
            }
        }
    };
    for (const PartCategory c : kBody) consider(c);
    for (const PartCategory c : kAccessories) consider(c);
    consider(PartCategory::Rims);
    return best;
}

uint32_t pick_event(const Career& career) {
    for (const uint32_t id : career.open_events())
        if (const CareerEvent* e = career.event(id); e && e->kind == 8) return id;
    for (const uint32_t id : career.open_events())
        if (career.entry_lock(id) == EntryLock::None) return id;
    return 0;
}

std::optional<Upgrade> missing_upgrade(const Career& career) {
    for (int level = 1; level <= kUpgradeLevels; ++level)
        for (const int path : frontend::kTuningPath)
            if (career.upgrade_unlocked(path, level) && !career.upgrade_bought(path, level) &&
                career.upgrade_bought(path, level - 1) &&  // the shop wants it installed first
                career.cash() >= float(career.upgrade_price(path, level)))
                return Upgrade{path, level};
    return std::nullopt;
}

std::optional<Upgrade> MenuPilot::next_part(const Career& career) const {
    if (const std::optional<Upgrade> buy = missing_upgrade(career)) return buy;
    const bool fitted = fitted_event_ && pick_event(career) == *fitted_event_;
    for (const int path : frontend::kTuningPath) {
        int level = kUpgradeLevels;
        while (!career.upgrade_bought(path, level)) --level;  // level 0 is always owned
        if (fitted) level = (std::min)(level, fitted_[size_t(path)]);
        if (career.levels()[size_t(path)] != level) return Upgrade{path, level};
    }
    return std::nullopt;
}

std::optional<bool> MenuPilot::take_reload_result() {
    std::optional<bool> r = reload_result_;
    reload_result_.reset();
    return r;
}

// Fokus auf den Knopf bringen, dann annehmen.
std::optional<MenuKey> MenuPilot::toward(const frontend::FrontEndFlow& menu, const char* object) {
    const frontend::PackagePlayer& page = menu.player();
    const int focus = page.focus();
    if (focus >= 0 && page.package().objects[size_t(focus)].hash == frontend::feng_hash(object)) {
        tries_ = direction_ = 0;
        last_focus_ = -2;
        return MenuKey::Accept;
    }
    // Ändert sich der Fokus, zählt wieder die Lage des Knopfes; steht er still, probiert er die Richtungen durch.
    if (focus == last_focus_)
        ++direction_;
    else
        direction_ = 0;
    last_focus_ = focus;
    if (++tries_ > 60) problem_ = std::string("Knopf ") + object + " nicht erreichbar";
    static const MenuKey kDirections[] = {MenuKey::Down, MenuKey::Up, MenuKey::Right, MenuKey::Left};
    // Zuerst in Richtung des Knopfes, auf der Achse mit dem größeren Abstand (die Suche des Menüs springt sonst von
    // Zeile zu Zeile, so erreicht EASY oder HARD im Briefing nur, wer links oder rechts sucht).
    const int want = page.package().find_object(frontend::feng_hash(object));
    if (direction_ == 0 && want >= 0 && focus >= 0) {
        const frontend::WorldTransform from = page.world(focus), to = page.world(want);
        const float dx = to.origin_x - from.origin_x, dy = to.origin_y - from.origin_y;
        return std::fabs(dx) >= std::fabs(dy) ? (dx < 0 ? MenuKey::Left : MenuKey::Right)
                                              : (dy < 0 ? MenuKey::Up : MenuKey::Down);
    }
    return kDirections[direction_ % 4];
}

MenuStep MenuPilot::profile(const frontend::FrontEndFlow& menu) {
    const frontend::ProfileScreens& profiles = menu.profile_screens();
    if (menu.typing()) {
        if (typed_ < driver_.size()) return {std::nullopt, driver_[typed_++]};
        typed_ = 0;
        return {std::nullopt, '\r'};
    }
    typed_ = 0;
    // Ein vorhandenes Profil laden, sonst NEW DRIVER PROFILE (dort ist nichts ausgewählt).
    if (profiles.contains(driver_)) {
        if (profiles.selected() == driver_) return {MenuKey::Accept};
        return {MenuKey::Down};
    }
    if (!profiles.selected().empty()) return {MenuKey::Up};
    return {MenuKey::Accept};
}

MenuStep MenuPilot::shop(const frontend::FrontEndFlow& menu, const Career& career) {
    const std::optional<Upgrade> wanted = next_part(career);
    if (!wanted) return {MenuKey::Back};
    const frontend::CareerShop& shop = menu.career_screens().shop();
    if (shop.path() != wanted->path) return {MenuKey::Down};
    // An owned level below the wanted one that was taken off goes back in first.
    const int installed = career.levels()[size_t(wanted->path)];
    const int level = installed + 1 < wanted->level ? wanted->level - 1 : wanted->level;
    if (shop.level() != level) return {shop.level() < level ? MenuKey::Right : MenuKey::Left};
    return {MenuKey::Accept};
}

std::string MenuPilot::trade_target(const Career& career) const {
    const uint32_t id = pick_event(career);
    const CareerEvent* e = id ? career.event(id) : nullptr;
    if (!e || tried_.count(id)) return {};
    const char* car = e->mode == kDragMode ? kDragCar : kRoadCar;
    return career.car() == car ? std::string() : car;
}

// "Trade In": the list, the performance of both cars, the question. One try per event: a car that costs more than the
// bank holds, or stars the new car cannot show, would send him back and forth for ever.
MenuStep MenuPilot::trade(const frontend::FrontEndFlow& menu, const Career& career, const std::string& car) {
    const frontend::GarageScreens& garage = menu.garage();
    auto is = [&](const char* name) { return std::strcmp(garage.package(), name) == 0; };
    if (is("MU_Garage.fng")) {
        scrolled_ = 0;
        return {towards(garage.index(), kGarageTradeIn)};
    }
    if (is("MU_PerformanceStats.fng")) return {MenuKey::Accept};
    if (is("MU_UG_TradeCarConfirm.fng")) {
        if (garage.index() != 0) return {MenuKey::Left};
        tried_.insert(pick_event(career));
        return {MenuKey::Accept};
    }
    const TradeOffer* offer = garage.offer();
    if (!offer) return {MenuKey::Back};
    const bool found = offer->car.name == car;
    if (found && float(offer->cost) <= career.cash()) return {MenuKey::Accept};
    if (!found && ++scrolled_ <= kCarScroll) return {MenuKey::Right};
    log_line("Autopilot: no trade to %s for event %u (%s)", car.c_str(), pick_event(career),
             found ? "too expensive" : "not offered");
    tried_.insert(pick_event(career));
    return {MenuKey::Back};
}

// CUSTOMIZE: performance parts through PERFORMANCE, visual parts through VISUAL, BODY or ACCESSORIES and the list of
// parts.
MenuStep MenuPilot::garage(const frontend::FrontEndFlow& menu, const Career& career) {
    const frontend::GarageScreens& garage = menu.garage();
    const char* page = garage.package();
    auto is = [&](const char* name) { return std::strcmp(page, name) == 0; };
    // On the page to the entry want, and take it.
    auto choose = [&](size_t want) -> MenuStep { return {towards(garage.index(), want)}; };
    const bool performance = next_part(career).has_value();
    const std::optional<Styling> style =
        performance ? std::nullopt : wanted_styling(career, garage.part_database().get());
    if (!performance && !style) {
        const std::string car = trade_target(career);
        return car.empty() ? MenuStep{MenuKey::Back} : trade(menu, career, car);
    }
    // The hub of the garage: VISUAL, PERFORMANCE.
    if (is("MU_Garage.fng")) {
        scrolled_ = 0;
        return choose(performance ? 1 : 0);
    }
    if (!style) return {MenuKey::Back};
    int body = -1, accessory = -1;
    for (int i = 0; i < 6; ++i)
        if (kBody[i] == style->category) body = i;
    for (int i = 0; i < 5; ++i)
        if (kAccessories[i] == style->category) accessory = i;
    const bool rims = style->category == PartCategory::Rims;
    if (is("MU_GaragePartsChooseVisual.fng"))
        return choose(rims ? kVisualRims : body >= 0 ? kVisualBody : kVisualAccessories);
    if (is("MU_GarageRimsBrandBrowser.fng") && rims) return choose(rim_brand_);
    if (is("MU_GaragePartsCategoryVisual.fng") && body >= 0) return choose(size_t(body));
    if (is("MU_GarageAccessoriesCategory.fng") && accessory >= 0) return choose(size_t(accessory));
    if (is("MU_GaragePartsBrowser.fng")) return parts_list(garage, *style);
    return {MenuKey::Back};
}

// The list of parts: on to the wanted level, rims brand by brand.
MenuStep MenuPilot::parts_list(const frontend::GarageScreens& garage, const Styling& style) {
    const ShopItem* item = garage.selected();
    if (!item || item->slot != category_slot(style.category)) return {MenuKey::Back};
    if (item->level == style.level && !item->locked) {
        scrolled_ = 0;
        return {MenuKey::Accept};
    }
    // The list opens on the installed part and stops at its ends: back to the first one, then through.
    if (scrolled_ == 0 && garage.index() > 0) return {MenuKey::Left};
    ++scrolled_;
    if (style.category == PartCategory::Rims && scrolled_ > kRimScroll) {
        // This brand does not have the level in the size of the car.
        scrolled_ = 0;
        if (++rim_brand_ >= kRimBrandTries) problem_ = "keine Felge der Stufe gefunden";
        return {MenuKey::Back};
    }
    if (scrolled_ > 200) problem_ = "Optikteil in der Liste nicht gefunden";
    return {MenuKey::Right};
}

// The open window: a question or a message.
MenuStep MenuPilot::answer(const frontend::FrontEndFlow& menu, const frontend::PackagePlayer& dialog,
                           const Career& career) {
    if (!menu.asking()) {
        if (menu.screen() == Screen::UgMenu && career.finished()) finale_seen_ = true;
        return {MenuKey::Accept};
    }
    if (menu.screen() == Screen::UgReward) return {MenuKey::Accept};  // the first part, the focus is on OK
    const bool ok = dialog.focus() == frontend::find_named(dialog, "button1");
    // "Install this part?", on the page of the shop when it goes back to stock.
    if (menu.screen() == Screen::UgBrand || menu.screen() == Screen::UgShop || menu.screen() == Screen::Garage)
        return {ok ? MenuKey::Accept : MenuKey::Left};
    if (reload_ != Reload::LogOut) return {MenuKey::Back};
    // "Warning! This will log you out": OK is button1, the focus is on Cancel.
    if (!ok) return {MenuKey::Left};
    reload_ = Reload::Load;
    return {MenuKey::Accept};
}

MenuStep MenuPilot::step(const frontend::FrontEndFlow& menu, const Career& career) {
    const CarPartDatabase* parts = menu.garage().part_database().get();
    if (const frontend::PackagePlayer* dialog = menu.dialog()) return answer(menu, *dialog, career);
    if (career.finished() && finale_seen_) to_credits_ = true;
    switch (menu.screen()) {
        case Screen::Splash:
            return {MenuKey::Accept};
        case Screen::Profile:
            return profile(menu);
        case Screen::MainMenu:
            return main_menu(menu, career);
        case Screen::UgExplained:
            return {toward(menu, "Accept_button")};
        case Screen::UgReward:
        case Screen::UgMagazine:
            return {MenuKey::Accept};
        case Screen::UgChooseCar:
            // Only cars he can pay are in the list; without the wanted one he takes what it shows in the end.
            if (menu.car() == kRoadCar || ++scrolled_ > kCarScroll) {
                scrolled_ = 0;
                return {MenuKey::Accept};
            }
            return {MenuKey::Right};
        case Screen::UgMenu:
            // After the finale the hub says so in a window first; wait for it.
            if (career.finished() && !finale_seen_) return {};
            if (reload_ == Reload::LogOut || to_credits_) return {MenuKey::Back};
            if (next_part(career) || wanted_styling(career, parts) || !trade_target(career).empty())
                return {toward(menu, "CUSTOMIZE")};
            return {toward(menu, "MapScreen")};
        case Screen::Garage:
            return garage(menu, career);
        case Screen::UgShop:
            return shop(menu, career);
        case Screen::UgBrand:
            return {MenuKey::Accept};  // the first one
        case Screen::UgMap:
            return map_screen(menu, career, parts);
        case Screen::UgBriefing: {
            const char* const kButtons[] = {"EASY", "MEDIUM", "HARD"};
            return {toward(menu, kButtons[difficulty_ < 0 || difficulty_ > 2 ? 1 : difficulty_])};
        }
        case Screen::Options:
            if (!to_credits_ || credits_seen_) return {MenuKey::Back};
            return {toward(menu, "Credits")};
        case Screen::Credits:
            if (!menu.credits().done()) return {};
            credits_seen_ = true;
            return {MenuKey::Back};
        default:
            return {MenuKey::Back};
    }
}

// Into the career, to the credits at the end, or out to the profile page to check a save by loading it again.
MenuStep MenuPilot::main_menu(const frontend::FrontEndFlow& menu, const Career& career) {
    if (reload_ == Reload::Load) {
        reload_result_ = career.save() == saved_;
        reload_ = Reload::No;
    }
    if (reload_ == Reload::LogOut) {
        saved_ = career.save();
        return {MenuKey::Back};
    }
    return {toward(menu, to_credits_ ? "Options" : "UndergroundMode")};
}

MenuStep MenuPilot::map_screen(const frontend::FrontEndFlow& menu, const Career& career, const CarPartDatabase* parts) {
    const uint32_t target = pick_event(career);
    if (!target) {
        if (!missing_upgrade(career) && !wanted_styling(career, parts)) problem_ = "kein fahrbares Event auf der Karte";
        return {MenuKey::Back};
    }
    // The map has just opened the next events: first to the garage if the next one wants another car or parts.
    if (next_part(career) || !trade_target(career).empty()) return {MenuKey::Back};
    if (menu.map_event() != target) return {MenuKey::Right};
    chosen_ = target;
    return {MenuKey::Accept};
}

}  // namespace nfsu::autopilot
