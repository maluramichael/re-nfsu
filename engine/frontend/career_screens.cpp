#include "frontend/career_screens.h"

#include <algorithm>
#include <cstdio>

#include "core/log.h"
#include "frontend/career_map.h"
#include "frontend/feng_renderer.h"
#include "frontend/feng_text.h"
#include "frontend/icon_row.h"
#include "game/career.h"
#include "game/decal_brands.h"

namespace nfsu::frontend {
namespace {
// Dialogtexte der Sperren (0x4c60a1..0x4c6175).
// 0x4c6186: bei einem Stern der feste Satz, sonst der mit "%d" (0x4c61bb).
constexpr uint32_t kNeedOneStar = 0x710de2c6;
constexpr uint32_t kNeedStars = 0x92ca3bd9;
constexpr uint32_t kNeedSafetyRace = 0x9837c6f6;
constexpr uint32_t kNeedUpgrades = 0xc00999e5;
constexpr uint32_t kBuyPart = 0x39223856;  // "Buy this part?"
// "Congratulations, you have completed Underground Mode! ..." nach dem Finale (Knotenpunkt 0x4eabc0).
constexpr uint32_t kCareerDone = 0xb0e803e8;

// Auftraggeber im Briefing (EventDesc +0x130): der Hash ist die Textur des Porträts (0x4ad7b0), der Name steht im
// Code (Briefing::GetHostName 0x4c55f0).
struct Host {
    uint32_t hash;
    const char* name;
};
constexpr Host kHosts[] = {{0x9dbcd681, "Jose"},   {0x9db8dfc0, "Chad"}, {0x9db972a3, "Dirt"},
                           {0x026cbb5b, "Klutch"}, {0x1784e6a4, "TJ"},   {0x4fdc36fd, "Samantha"},
                           {0x54f6e4eb, "Eddie"},  {0x9dc2505b, "Todd"}, {0x9dbd7c56, "Kurt"},
                           {0xd8fbe4de, "Melissa"}};

// Der Text, den das Paket für ein Objekt vorsieht, mit "%s" durch value ersetzt; ohne "%s" nur value.
std::u16string formatted(const PackagePlayer& player, const char* name, const LanguageTable& language,
                         const std::u16string& value) {
    const int o = find_named(player, name);
    if (o < 0) return value;
    std::u16string text = object_text(player.package().objects[size_t(o)], player.state(size_t(o)), &language);
    const size_t at = text.find(u"%s");
    return at == std::u16string::npos ? value : text.replace(at, 2, value);
}

// Beschreibung mit "%s" für das Zeitlimit (Time-Trial); Format m:ss.00 vermutet.
std::u16string with_time_limit(std::u16string text, float seconds) {
    const size_t at = text.find(u"%s");
    if (at == std::u16string::npos) return text;
    char buf[32];
    const int m = int(seconds / 60);
    std::snprintf(buf, sizeof(buf), "%d:%05.2f", m, seconds - float(m * 60));
    return text.replace(at, 2, widen(buf));
}
}  // namespace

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

void CareerScreens::pick_event(uint32_t event) {
    briefing_event_ = event;
    if (!career_) return;
    const auto& open = career_->open_events();
    const auto at = std::find(open.begin(), open.end(), event);
    if (at != open.end()) map_index_ = size_t(at - open.begin());
}

// Event 0 gewonnen -> Knotenpunkt (Fortsetzen) oder Autowahl; sonst MU_UG_Explained, dessen Accept den Prolog startet
// (Film 01_DAY, Event 0 auf Strecke 1003). Der Entwicklerschalter [0x735e74] nimmt den Überspring-Pfad: Reset, Event 0
// starten und gewinnen, Startauto kaufen, Knotenpunkt.
std::optional<Screen> CareerScreens::enter(const std::string& start_car, int start_car_price) {
    if (!career_) {
        log_line("Frontend: GO UNDERGROUND ohne Karrieredaten");
        return std::nullopt;
    }
    finale_told_ = false;
    if (!career_->active() || career_->status(0) != EventStatus::Won) {
        if (!skip_prolog_) return Screen::UgExplained;
        career_->new_game(start_car, 1, start_car_price);
        log_line("Frontend: neue Karriere (Überspring-Pfad), Auto %s, Bargeld %.0f", start_car.c_str(),
                 career_->cash());
        save_requested_ = true;
    }
    return hub();
}

void CareerScreens::begin_prolog() {
    career_->begin_prolog(1);
    start_ = CareerStart{0, 1};
    log_line("Frontend: neue Karriere, Prolog (Event 0)");
}

Screen CareerScreens::hub() const {
    if (career_->needs_first_car()) return Screen::UgChooseCar;
    return career_->status(0) == EventStatus::Won ? Screen::UgMenu : Screen::MainMenu;
}

Screen CareerScreens::buy_first_car(const std::string& car, int price) {
    career_->buy_car(car, price);
    log_line("Frontend: erstes Auto %s, Bargeld %.0f", car.c_str(), career_->cash());
    save_requested_ = true;
    return Screen::UgMenu;
}

bool CareerScreens::is_finale_message(uint32_t message) {
    return message == kCareerDone;
}

std::optional<uint32_t> CareerScreens::take_dialog() {
    std::optional<uint32_t> d = dialog_;
    dialog_.reset();
    return d;
}

void CareerScreens::setup(Screen screen, PackagePlayer& player, PackagePlayer* garage, const LanguageTable& language) {
    if (screen == Screen::UgMenu) {
        setup_menu(player, language);
    } else if (screen == Screen::UgMap) {
        // Karte 0x4c46a0: höchstens 12 offene Events (RefreshOpenEvents 0x5a2270).
        if (career_) career_->refresh_open_events();
        if (career_ && map_index_ >= career_->open_events().size()) map_index_ = 0;
        // Ist ein Safety Race offen, steht der Cursor darauf (Liste 0x4c4a60).
        if (career_)
            for (size_t i = 0; i < career_->open_events().size(); ++i) {
                const CareerEvent* e = career_->event(career_->open_events()[i]);
                if (e && e->kind == 8) map_index_ = i;
            }
        show_map_event(player, language);
    } else if (screen == Screen::UgBriefing) {
        setup_briefing(player, language);
    } else if (screen == Screen::UgShop && career_) {
        if (keep_choice_) {
            keep_choice_ = false;
            shop_.show(player, garage);
            return;
        }
        shop_changed_ = false;
        shop_.open(*career_, player, garage, language);
    } else if (screen == Screen::UgBrand && career_) {
        brands_.open(packages_for(packages_, shop_.path(), shop_.level()));
        brands_.show(player, language);
    }
}

// Knotenpunkt 0x4eabc0: Bargeld in "cashola" ("Bank: %s"). Nach dem Finale sperrt das Spiel RACE MAP, SAVE und
// CUSTOMIZE und meldet das.
void CareerScreens::setup_menu(PackagePlayer& player, const LanguageTable& language) {
    const std::u16string cash = money(int(career_ ? career_->cash() : 0));
    set_named_text(player, "cashola", formatted(player, "cashola", language, cash));
    if (career_ && career_->finished()) {
        for (const char* name : {"MapScreen", "SAVE", "CUSTOMIZE"}) player.set_inactive(find_named(player, name));
        if (!finale_told_) dialog_ = kCareerDone;
        finale_told_ = true;
        player.set_focus(find_named(player, "UGRanking"));
        return;
    }
    player.set_focus(find_named(player, "MapScreen"));
}

void CareerScreens::show_map_event(PackagePlayer& player, const LanguageTable& language) {
    const uint32_t id = map_event();
    const CareerEvent* e = career_ && id ? career_->event(id) : nullptr;
    if (!e) {
        set_named_text(player, "EventName", std::u16string());
        set_named_text(player, "Message_Blurb", std::u16string());
        return;
    }
    // EventMap::ShowEventSummary 0x4c4c60: Titel EVENT_%d_TITLE, Modus-Text, Runden; Fortschritt 0x5a1da0.
    static const char* const kModeText[] = {"Circuit", "Drag", "Sprint", "Drift", "Time Trial", "Lap Knock Out"};
    const std::string mode = e->kind == 1 ? "Tournament" : e->mode < 6 ? kModeText[e->mode] : "";
    set_named_text(player, "EventName", widen(mode));
    set_named_text(player, "Message_Blurb", language_label(language, "EVENT_" + std::to_string(id) + "_TITLE"));
    set_named_text(player, "LAPSNUMBER",
                   e->stages.empty() ? std::string() : "Laps: " + std::to_string(int(e->stages[0].laps)));
    // Runden zeigt das Spiel nur bei Rundkurs, Drift und Knockout (0x4c4d3b..).
    show_named(player, "LAPSNUMBER", e->mode == 0 || e->mode == 3 || e->mode == 5);
    // Liste 0x4c4a60: je offenem Event ein Symbol der Rennart, das gewählte in der Mitte.
    std::vector<std::string> icons;
    for (uint32_t open : career_->open_events()) {
        const CareerEvent* x = career_->event(open);
        icons.push_back(x ? mode_icon_name(x->mode, x->kind == 1) : std::string());
    }
    show_event_thumbs(player, icons, std::min(map_index_, icons.size() - 1));
    int won = 0, total = 0;
    for (const CareerEvent& x : career_->events())
        if (x.kind != 8) ++total, won += career_->status(x.id) == EventStatus::Won;
    set_named_text(player, "UNDERGROUND_PERCENTAGE_COMPLETE",
                   std::to_string(total ? won * 100 / total : 0) + "% Complete");
    log_line("Frontend: Karte Event %u (%zu von %zu offen)", id, map_index_ + 1, career_->open_events().size());
}

// Briefing 0x4c5680: Titel, Beschreibung EVENT_%d_DESCRIPTION, drei Preisgelder, Auftraggeber.
void CareerScreens::setup_briefing(PackagePlayer& player, const LanguageTable& language) {
    const CareerEvent* e = career_ ? career_->event(briefing_event_) : nullptr;
    if (!e) return;
    const std::string id = std::to_string(briefing_event_);
    set_named_text(player, "TrackName", language_label(language, "EVENT_" + id + "_TITLE"));
    set_named_text(player, "EventDescBlurb",
                   with_time_limit(language_label(language, "EVENT_" + id + "_DESCRIPTION"),
                                   e->time_limit[std::clamp(career_->difficulty(), 0, 2)]));
    const char* const purse[3] = {"easy_purse", "medium_purse", "hard_purse"};
    for (int d = 0; d < 3; ++d) set_named_text(player, purse[d], money(int(e->purse[d])));
    // Auftraggeber (0x4c5b3d..0x4c5b87): Porträt "Heads" mit der Textur des Hashes, Name in "CharacterName"; ohne
    // Auftraggeber ist der Kasten weg.
    const char* host = nullptr;
    for (const Host& h : kHosts)
        if (h.hash == e->host) host = h.name;
    for (const char* n : {"MessengerBlurb", "Messenger", "CharacterName", "Heads"})
        show_named(player, n, host != nullptr);
    if (host) {
        player.set_texture(find_named(player, "Heads"), e->host);
        set_named_text(player, "CharacterName", std::string(host));
    }
    player.set_focus(find_named(player, "MEDIUM"));
}

std::optional<Screen> CareerScreens::accept(Screen screen, uint32_t object_hash) {
    switch (screen) {
        case Screen::UgMenu:
            if (object_hash == feng_hash("MapScreen")) return Screen::UgMap;
            if (object_hash == feng_hash("CUSTOMIZE")) break;  // Garage, übernimmt FrontEndFlow
            if (object_hash == feng_hash("SAVE"))
                save_requested_ = true, log_line("Frontend: Karriere speichern");
            else
                log_line("Frontend: Knotenpunkt-Knopf %08x kommt mit späteren Meilensteinen", object_hash);
            break;
        case Screen::UgMap:
            if (map_event()) {
                briefing_event_ = map_event();
                return Screen::UgBriefing;
            }
            break;
        case Screen::UgBriefing: {
            if (object_hash == feng_hash("DECLINE")) return Screen::UgMap;
            const int d = object_hash == feng_hash("EASY")     ? 0
                          : object_hash == feng_hash("HARD")   ? 2
                          : object_hash == feng_hash("MEDIUM") ? 1
                                                               : -1;
            if (d < 0 || !career_) break;
            const EntryLock lock = career_->entry_lock(briefing_event_);
            if (lock != EntryLock::None) {
                dialog_count_ = 0;
                const char* why = "Leistungsteile fehlen";
                dialog_ = kNeedUpgrades;
                if (lock == EntryLock::SafetyRace) {
                    dialog_ = kNeedSafetyRace;
                    why = "erst Safety Race";
                } else if (lock == EntryLock::Stars) {
                    const CareerEvent* e = career_->event(briefing_event_);
                    dialog_count_ = e ? int(e->required_stars) : 0;
                    dialog_ = dialog_count_ == 1 ? kNeedOneStar : kNeedStars;
                    why = "Rufsterne fehlen";
                }
                log_line("Frontend: Event %u gesperrt (%s)", briefing_event_, why);
                break;
            }
            start_ = CareerStart{briefing_event_, d};
            log_line("Frontend: Karriere Event %u, Schwierigkeit %d", briefing_event_, d);
            break;
        }
        case Screen::UgShop:
            return accept_part();
        case Screen::UgBrand:
            question_ = shop_.owned() ? question_text::kInstallPart : kBuyPart;  // 0x50bb70, 0x50bbc0
            break;
        default:
            break;
    }
    return std::nullopt;
}

// The order of the checks is that of the tuner page (0x50b2d0).
std::optional<Screen> CareerScreens::accept_part() {
    if (shop_.locked()) return std::nullopt;
    dialog_ = shop_.refusal();
    if (dialog_) return std::nullopt;
    if (shop_.level() == 0) {
        question_ = question_text::kInstallPart;
        return std::nullopt;
    }
    if (!packages_for(packages_, shop_.path(), shop_.level()).empty()) {
        keep_choice_ = true;
        return Screen::UgBrand;
    }
    if (shop_.accept()) shop_changed_ = true;
    return std::nullopt;
}

std::optional<uint32_t> CareerScreens::take_question() {
    return std::exchange(question_, std::nullopt);
}

void CareerScreens::take_part(const LanguageTable& language, const CarPartDatabase* parts) {
    keep_choice_ = true;
    const bool purchase = !shop_.owned();
    if (!shop_.accept(brands_.brand())) return;
    shop_changed_ = true;
    if (purchase && parts) open_decals(language, *parts);
}

void CareerScreens::open_decals(const LanguageTable& language, const CarPartDatabase& parts) {
    for (const uint8_t number : brands_.brands()) {
        const std::string name = to_utf8(language_label(language, "BRAND_" + std::to_string(number)));
        if (const uint32_t brand = decal_brand_named(parts, name)) career_->garage().brands.insert(brand);
    }
}

Screen CareerScreens::back(Screen screen) {
    if (screen == Screen::UgBrand) return Screen::UgShop;
    if (screen == Screen::UgShop) {
        // Die Garage speichert beim Verlassen, wenn sich etwas geändert hat (0x4c9570, 0x4c96f0).
        if (shop_changed_) save_requested_ = true;
        return Screen::UgMenu;
    }
    return screen == Screen::UgBriefing ? Screen::UgMap : screen == Screen::UgMap ? Screen::UgMenu : Screen::MainMenu;
}

bool CareerScreens::move(Screen screen, int dx, int dy, PackagePlayer& player, PackagePlayer* garage,
                         const LanguageTable& language) {
    if (screen == Screen::UgShop) {
        if (dy != 0)
            shop_.move_row(dy);
        else
            shop_.move_level(dx);
        shop_.show(player, garage);
        return true;
    }
    if (screen == Screen::UgBrand) {
        brands_.move(dx + dy);
        brands_.show(player, language);
        return true;
    }
    if (screen != Screen::UgMap) return false;
    const size_t n = career_ ? career_->open_events().size() : 0;
    const int dir = dx + dy;
    if (n != 0 && dir != 0) {
        map_index_ = (map_index_ + n + size_t(dir < 0 ? -1 : 1)) % n;
        show_map_event(player, language);
    }
    return true;
}

}  // namespace nfsu::frontend
