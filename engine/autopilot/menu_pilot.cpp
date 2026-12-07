#include "autopilot/menu_pilot.h"

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/tuning_rows.h"

namespace nfsu::autopilot {

using frontend::MenuKey;
using frontend::Screen;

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
                career.cash() >= float(career.upgrade_price(path, level)))
                return Upgrade{path, level};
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
    if (focus == last_focus_) ++direction_;
    last_focus_ = focus;
    if (++tries_ > 60) problem_ = std::string("Knopf ") + object + " nicht erreichbar";
    static const MenuKey kDirections[] = {MenuKey::Down, MenuKey::Up, MenuKey::Right, MenuKey::Left};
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
    const std::optional<Upgrade> wanted = missing_upgrade(career);
    if (!wanted) return {MenuKey::Back};
    const frontend::CareerShop& shop = menu.career_screens().shop();
    if (shop.path() != wanted->path) return {MenuKey::Down};
    if (shop.level() != wanted->level) return {shop.level() < wanted->level ? MenuKey::Right : MenuKey::Left};
    return {MenuKey::Accept};
}

MenuStep MenuPilot::step(const frontend::FrontEndFlow& menu, const Career& career) {
    if (const frontend::PackagePlayer* dialog = menu.dialog()) {
        if (menu.asking()) {
            if (reload_ != Reload::LogOut) return {MenuKey::Back};
            // "Warning! This will log you out": OK ist button1, der Fokus steht auf Cancel.
            if (dialog->focus() != frontend::find_named(*dialog, "button1")) return {MenuKey::Left};
            reload_ = Reload::Load;
            return {MenuKey::Accept};
        }
        if (menu.screen() == Screen::UgMenu && career.finished()) finale_seen_ = true;
        return {MenuKey::Accept};
    }
    if (career.finished() && finale_seen_) to_credits_ = true;
    switch (menu.screen()) {
        case Screen::Profile:
            return profile(menu);
        case Screen::MainMenu:
            if (reload_ == Reload::Load) {
                reload_result_ = career.save() == saved_;
                reload_ = Reload::No;
            }
            if (reload_ == Reload::LogOut) {
                saved_ = career.save();
                return {MenuKey::Back};
            }
            return {toward(menu, to_credits_ ? "Options" : "UndergroundMode")};
        case Screen::UgMenu:
            // Nach dem Finale meldet der Knotenpunkt das erst in einem Fenster; darauf warten.
            if (career.finished() && !finale_seen_) return {};
            if (reload_ == Reload::LogOut || to_credits_) return {MenuKey::Back};
            return {toward(menu, missing_upgrade(career) ? "CUSTOMIZE" : "MapScreen")};
        case Screen::Garage:
            if (!missing_upgrade(career)) return {MenuKey::Back};
            // Knoten der Garage: VISUAL, PERFORMANCE.
            return {menu.garage().index() == 1 ? MenuKey::Accept : MenuKey::Right};
        case Screen::UgShop:
            return shop(menu, career);
        case Screen::UgMap: {
            const uint32_t target = pick_event(career);
            if (!target) {
                if (!missing_upgrade(career)) problem_ = "kein fahrbares Event auf der Karte";
                return {MenuKey::Back};
            }
            if (menu.map_event() != target) return {MenuKey::Right};
            chosen_ = target;
            return {MenuKey::Accept};
        }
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

}  // namespace nfsu::autopilot
