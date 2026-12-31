#pragma once
// Menülogik des Autopiloten: liest Bildschirm, Fokus und Karriere und wählt die nächste Taste. Der Weg ist der eines
// Spielers: Profil anlegen, GO UNDERGROUND, freie Leistungsteile kaufen (CUSTOMIZE), Optikteile, wenn ein Turnier
// Rufsterne verlangt (CUSTOMIZE, VISUAL: Karosserie, Zubehör, Felgen), trade to the car for the next kind of race
// (CUSTOMIZE, TRADE IN; first car on purpose), Event auf der Karte wählen,
// Schwierigkeit im Briefing; nach jedem Event abmelden und das Profil neu laden; nach dem Finale OPTIONS, CREDITS.
#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>

#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "game/parts_shop.h"

namespace nfsu::autopilot {

struct MenuStep {
    std::optional<frontend::MenuKey> key;
    char typed = 0;
};

// Nächstes Event der Karte wie Career::next_event, aber nur gelesen: ein offenes Safety Race zuerst, sonst das
// kleinste offene ohne Sperre. 0: keins fahrbar.
uint32_t pick_event(const Career& career);
// Freigeschaltetes, bezahlbares Leistungsteil, das noch fehlt (Pfad und Stufe), niedrigste Stufe zuerst.
struct Upgrade {
    int path = 0;
    int level = 0;
};
std::optional<Upgrade> missing_upgrade(const Career& career);
using PartLevels = std::array<int, 11>;  // Career::levels
// Rufsterne, die das billigste gesperrte offene Turnier verlangt und dem Karriereauto fehlen, 0 = keine Sperre.
int wanted_stars(const Career& career);
// Das nächste Optikteil dafür: Kategorie und Stufe mit den meisten Punkten je Dollar, nur freigeschaltet, bezahlbar
// und besser als das eingebaute. Leer: keine Sterne nötig oder nichts zu kaufen.
struct Styling {
    PartCategory category = PartCategory::FrontBumper;
    int level = 0;
};
std::optional<Styling> wanted_styling(const Career& career, const CarPartDatabase* parts);

class MenuPilot {
public:
    void set(std::string driver, int difficulty) { driver_ = std::move(driver), difficulty_ = difficulty; }
    // Nach einem Event: einmal abmelden und das Profil neu laden.
    void request_reload() { reload_ = Reload::LogOut; }
    bool reloading() const { return reload_ != Reload::No; }
    // Drive this event with these parts only, all the others with everything he owns.
    void fit_for(uint32_t event, const PartLevels& levels) { fitted_event_ = event, fitted_ = levels; }
    // Alles gefahren: zum Abspann.
    void show_credits() { to_credits_ = true; }

    MenuStep step(const frontend::FrontEndFlow& menu, const Career& career);

    // Einmalig true, wenn das neu geladene Profil denselben Stand hat bzw. nicht (leer: noch nichts geprüft).
    std::optional<bool> take_reload_result();
    bool credits_seen() const { return credits_seen_; }
    bool finale_seen() const { return finale_seen_; }
    uint32_t chosen_event() const { return chosen_; }
    // Warum es nicht weitergeht, leer = geht.
    const std::string& problem() const { return problem_; }

private:
    enum class Reload { No, LogOut, Load };
    std::optional<frontend::MenuKey> toward(const frontend::FrontEndFlow& menu, const char* object);
    MenuStep answer(const frontend::FrontEndFlow& menu, const frontend::PackagePlayer& dialog, const Career& career);
    MenuStep main_menu(const frontend::FrontEndFlow& menu, const Career& career);
    MenuStep map_screen(const frontend::FrontEndFlow& menu, const Career& career, const CarPartDatabase* parts);
    MenuStep profile(const frontend::FrontEndFlow& menu);
    MenuStep shop(const frontend::FrontEndFlow& menu, const Career& career);
    MenuStep garage(const frontend::FrontEndFlow& menu, const Career& career);
    MenuStep parts_list(const frontend::GarageScreens& garage, const Styling& style);
    // The part to buy, else the owned one to put in or the level to go back to for the next event.
    std::optional<Upgrade> next_part(const Career& career) const;
    // The car for the next event if it is not the career car, else empty.
    std::string trade_target(const Career& career) const;
    MenuStep trade(const frontend::FrontEndFlow& menu, const Career& career, const std::string& car);

    std::string driver_ = "Autopilot";
    int difficulty_ = 1;
    Reload reload_ = Reload::No;
    std::string saved_;  // Stand vor dem Abmelden
    std::optional<bool> reload_result_;
    bool to_credits_ = false;
    bool credits_seen_ = false;
    bool finale_seen_ = false;
    uint32_t chosen_ = 0;
    size_t typed_ = 0;
    // Suche nach einem Knopf: Richtung wechseln, wenn sie nichts Neues zeigt.
    int direction_ = 0;
    int tries_ = 0;
    int last_focus_ = -2;
    std::set<uint32_t> tried_;  // events he has already traded (or failed to trade) for
    std::optional<uint32_t> fitted_event_;
    PartLevels fitted_{};
    int scrolled_ = 0;      // Tasten in Teile- oder Autoliste ohne Fund
    size_t rim_brand_ = 0;  // Felgenmarke, die er gerade durchsucht
    std::string problem_;
};

}  // namespace nfsu::autopilot
