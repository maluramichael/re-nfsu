#include "frontend/career_screens.h"

#include <algorithm>

#include "core/log.h"
#include "frontend/feng_text.h"
#include "game/career.h"

namespace nfsu::frontend {

std::optional<CareerStart> CareerScreens::take_start() {
    std::optional<CareerStart> r = start_;
    start_.reset();
    return r;
}

bool CareerScreens::take_save_request() {
    const bool r = save_requested_;
    save_requested_ = false;
    return r;
}

uint32_t CareerScreens::map_event() const {
    if (!career_ || career_->open_events().empty()) return 0;
    return career_->open_events()[std::min(map_index_, career_->open_events().size() - 1)];
}

// Event 0 gewonnen -> Knotenpunkt (Fortsetzen); sonst der Überspring-Pfad des Originals: Reset, Event 0 starten und
// gewinnen, Startauto kaufen, Knotenpunkt. Der Prolog (MU_UG_Explained, Filme, Event 0) kommt mit den Filmen.
std::optional<Screen> CareerScreens::enter(const std::string& start_car) {
    if (!career_) {
        log_line("Frontend: GO UNDERGROUND ohne Karrieredaten");
        return std::nullopt;
    }
    if (!career_->active() || career_->status(0) != EventStatus::Won) {
        career_->new_game(start_car, 1);
        log_line("Frontend: neue Karriere (Überspring-Pfad), Auto %s, Bargeld %.0f", start_car.c_str(), career_->cash());
        save_requested_ = true;
    }
    return Screen::UgMenu;
}

void CareerScreens::setup(Screen screen, PackagePlayer& player, const LanguageTable& language) {
    if (screen == Screen::UgMenu) {
        setup_menu(player);
    } else if (screen == Screen::UgMap) {
        // Karte 0x4c46a0: höchstens 12 offene Events (RefreshOpenEvents 0x5a2270).
        if (career_) career_->refresh_open_events();
        if (career_ && map_index_ >= career_->open_events().size()) map_index_ = 0;
        show_map_event(player, language);
    } else if (screen == Screen::UgBriefing) {
        setup_briefing(player, language);
    }
}

// Knotenpunkt 0x4eabc0: Bargeld in "cashola".
void CareerScreens::setup_menu(PackagePlayer& player) {
    set_named_text(player, "cashola", "$" + std::to_string(int(career_ ? career_->cash() : 0)));
    player.set_focus(find_named(player, "MapScreen"));
}

void CareerScreens::show_map_event(PackagePlayer& player, const LanguageTable& language) {
    const uint32_t id = map_event();
    const CareerEvent* e = career_ && id ? career_->event(id) : nullptr;
    if (!e) {
        set_named_text(player, "EventName", std::u16string());
        return;
    }
    // EventMap::ShowEventSummary 0x4c4c60: Titel EVENT_%d_TITLE, Modus-Text, Runden; Fortschritt 0x5a1da0.
    static const char* const kModeText[] = {"Circuit", "Drag", "Sprint", "Drift", "Time Trial", "Lap Knock Out"};
    std::u16string title = language_label(language, "EVENT_" + std::to_string(id) + "_TITLE");
    const std::string mode = e->kind == 1 ? "Tournament" : e->mode < 6 ? kModeText[e->mode] : "";
    title += u"  (" + widen(mode) + u")";
    set_named_text(player, "EventName", title);
    set_named_text(player, "LAPSNUMBER", e->stages.empty() ? std::string() : std::to_string(int(e->stages[0].laps)));
    int won = 0, total = 0;
    for (const CareerEvent& x : career_->events())
        if (x.kind != 8) ++total, won += career_->status(x.id) == EventStatus::Won;
    set_named_text(player, "UNDERGROUND_PERCENTAGE_COMPLETE", std::to_string(total ? won * 100 / total : 0) + "%");
    log_line("Frontend: Karte Event %u (%zu von %zu offen)", id, map_index_ + 1, career_->open_events().size());
}

// Briefing 0x4c5680: Titel, Beschreibung EVENT_%d_DESCRIPTION, drei Preisgelder; Auftraggeber noch ausgeblendet.
void CareerScreens::setup_briefing(PackagePlayer& player, const LanguageTable& language) {
    const CareerEvent* e = career_ ? career_->event(briefing_event_) : nullptr;
    if (!e) return;
    const std::string id = std::to_string(briefing_event_);
    set_named_text(player, "TrackName", language_label(language, "EVENT_" + id + "_TITLE"));
    set_named_text(player, "EventDescBlurb", language_label(language, "EVENT_" + id + "_DESCRIPTION"));
    const char* const purse[3] = {"easy_purse", "medium_purse", "hard_purse"};
    for (int d = 0; d < 3; ++d) set_named_text(player, purse[d], "$" + std::to_string(int(e->purse[d])));
    hide_prefixed(player, "MessengerBlurb");
    player.set_focus(find_named(player, "MEDIUM"));
}

std::optional<Screen> CareerScreens::accept(Screen screen, uint32_t object_hash) {
    switch (screen) {
        case Screen::UgMenu:
            if (object_hash == feng_hash("MapScreen")) return Screen::UgMap;
            if (object_hash == feng_hash("SAVE")) save_requested_ = true, log_line("Frontend: Karriere speichern");
            else log_line("Frontend: Knotenpunkt-Knopf %08x kommt mit späteren Meilensteinen", object_hash);
            break;
        case Screen::UgMap:
            if (map_event()) {
                briefing_event_ = map_event();
                return Screen::UgBriefing;
            }
            break;
        case Screen::UgBriefing: {
            if (object_hash == feng_hash("DECLINE")) return Screen::UgMap;
            const int d = object_hash == feng_hash("EASY") ? 0 : object_hash == feng_hash("HARD") ? 2
                          : object_hash == feng_hash("MEDIUM") ? 1 : -1;
            if (d < 0) break;
            start_ = CareerStart{briefing_event_, d};
            log_line("Frontend: Karriere Event %u, Schwierigkeit %d", briefing_event_, d);
            break;
        }
        default: break;
    }
    return std::nullopt;
}

Screen CareerScreens::back(Screen screen) const {
    return screen == Screen::UgBriefing ? Screen::UgMap : screen == Screen::UgMap ? Screen::UgMenu : Screen::MainMenu;
}

void CareerScreens::step(Screen screen, int dir, PackagePlayer& player, const LanguageTable& language) {
    if (screen != Screen::UgMap || !career_ || dir == 0) return;
    const size_t n = career_->open_events().size();
    if (n == 0) return;
    map_index_ = (map_index_ + n + size_t(dir < 0 ? -1 : 1)) % n;
    show_map_event(player, language);
}

}  // namespace nfsu::frontend
