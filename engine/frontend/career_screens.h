#pragma once
// Die Bildschirme der Karriere ("GO UNDERGROUND") auf den Originalpaketen: Knotenpunkt, Karte, Briefing. Füllt die
// Pakete aus game/career.h und wertet die Tasten aus; welches Paket läuft, entscheidet FrontEndFlow.
#include <cstdint>
#include <optional>
#include <string>

#include "frontend/career_shop.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "frontend/screen.h"

namespace nfsu {
class Career;
}

namespace nfsu::frontend {

// Wunsch des Menüs nach einem Karriererennen (Briefing EASY/MEDIUM/HARD, Start 0x4c5df0).
struct CareerStart {
    uint32_t event_id = 0;
    int difficulty = 1;
};

class CareerScreens {
public:
    void set_career(Career* career) { career_ = career; }
    Career* career() const { return career_; }

    // GO UNDERGROUND (Screen_MU_Main_PC 0x4b3240, Pfad 0x4b3513..0x4b35c4): Zielbildschirm, nullopt ohne Karriere.
    // Ohne Karriere im Profil kommt erst der Willkommenstext (UgExplained); sein Accept ruft begin().
    std::optional<Screen> enter();
    // Neue Karriere über den Überspring-Pfad, dann der Knotenpunkt.
    Screen begin(const std::string& start_car, int start_car_price);
    // Nach dem Laden des Pakets: Texte und Fokus setzen.
    // garage: Hintergrundpaket GarageMain oder nullptr.
    void setup(Screen screen, PackagePlayer& player, PackagePlayer* garage, const LanguageTable& language);
    // Annehmen auf diesem Objekt: nächster Bildschirm oder nullopt (bleiben).
    std::optional<Screen> accept(Screen screen, uint32_t object_hash);
    // Zurück: Zielbildschirm.
    Screen back(Screen screen);
    // Pfeiltasten: Karte blättern (0x4c4be0), in CUSTOMIZE Pfad (hoch/runter) und Stufe (links/rechts). false: nicht
    // zuständig, der Fokus soll wandern.
    bool move(Screen screen, int dx, int dy, PackagePlayer& player, PackagePlayer* garage,
              const LanguageTable& language);
    // Meldung eines gesperrten Events (Sprachtext-Hash) für GenericOKDialogMedium.fng.
    std::optional<uint32_t> take_dialog();
    int dialog_count() const { return dialog_count_; }  // Zahl für das "%d" der Meldung, 0 = keine

    // Die Meldung nach dem Finale (Knotenpunkt 0x4eabc0); danach folgt die Rangliste.
    static bool is_finale_message(uint32_t message);

    uint32_t map_event() const;  // gewähltes Event der Karte, 0 = keins
    const CareerShop& shop() const { return shop_; }
    std::optional<CareerStart> take_start();
    bool take_save_request();  // SAVE im Knotenpunkt, neue Karriere

private:
    void setup_menu(PackagePlayer& player, const LanguageTable& language);
    void show_map_event(PackagePlayer& player, const LanguageTable& language);
    void setup_briefing(PackagePlayer& player, const LanguageTable& language);

    Career* career_ = nullptr;
    size_t map_index_ = 0;
    uint32_t briefing_event_ = 0;
    std::optional<CareerStart> start_;
    std::optional<uint32_t> dialog_;
    int dialog_count_ = 0;
    CareerShop shop_;
    bool shop_changed_ = false;
    bool save_requested_ = false;
    bool finale_told_ = false;  // die Meldung kommt einmal, nicht nach jedem Zurück aus der Rangliste
};

}  // namespace nfsu::frontend
