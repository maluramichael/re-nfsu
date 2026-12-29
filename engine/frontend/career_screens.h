#pragma once
// Die Bildschirme der Karriere ("GO UNDERGROUND") auf den Originalpaketen: Knotenpunkt, Karte, Briefing. Füllt die
// Pakete aus game/career.h und wertet die Tasten aus; welches Paket läuft, entscheidet FrontEndFlow.
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "assets/part_packages.h"
#include "frontend/brand_page.h"
#include "frontend/career_shop.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "frontend/screen.h"

namespace nfsu {
class Career;
class CarPartDatabase;
}  // namespace nfsu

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
    // The brands of the performance shop. Without them a part is bought at once, there is no page to show.
    void set_part_packages(std::vector<PartPackage> packages) { packages_ = std::move(packages); }
    const std::vector<PartPackage>& part_packages() const { return packages_; }

    // GO UNDERGROUND (Screen_MU_Main_PC 0x4b3240, Pfad 0x4b3513..0x4b35c4): Zielbildschirm, nullopt ohne Karriere.
    // Ohne gewonnenes Event 0 im Profil kommt erst der Willkommenstext (UgExplained); sein Accept ruft begin_prolog().
    // Mit gesetztem Entwicklerschalter [0x735e74] (set_skip_prolog) legt GO UNDERGROUND die Karriere sofort an.
    std::optional<Screen> enter(const std::string& start_car, int start_car_price);
    void set_skip_prolog(bool skip) { skip_prolog_ = skip; }
    bool skip_prolog() const { return skip_prolog_; }
    // Prolog: neue Karriere, Event 0 starten (der Film 01_DAY und das Rennen kommen über take_start()).
    void begin_prolog();
    // Zielbildschirm nach einem Karriererennen und beim Fortsetzen (0x4ab670, Fall 6): Autowahl, solange das erste
    // Auto fehlt, Hauptmenü nach verlorenem Prolog, sonst der Knotenpunkt.
    Screen hub() const;
    // MU_UG_ChooseCareerCar: das Auto buchen (Career::BuyCar 0x4c41cf) und in den Knotenpunkt.
    Screen buy_first_car(const std::string& car, int price);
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

    uint32_t briefing_event() const { return briefing_event_; }
    uint32_t map_event() const;       // gewähltes Event der Karte, 0 = keins
    void pick_event(uint32_t event);  // cursor of the map and briefing on this event
    const CareerShop& shop() const { return shop_; }
    const BrandPage& brands() const { return brands_; }
    // Text of the question after Accept on a brand or on stock (GenericDialog.fng), then take_part() is the Yes. After
    // it the shop comes back with the same row and level.
    std::optional<uint32_t> take_question();
    // Buys or installs the part of the shop with the chosen brand. Buying opens the decals of all brands of the package
    // (0x50bcc5), installing does not.
    void take_part(const LanguageTable& language, const CarPartDatabase* parts);
    void look_at_part(int row, int level) { shop_.look_at(row, level); }
    std::optional<CareerStart> take_start();
    bool take_save_request();  // SAVE im Knotenpunkt, neue Karriere

private:
    void open_decals(const LanguageTable& language, const CarPartDatabase& parts);
    void setup_menu(PackagePlayer& player, const LanguageTable& language);
    void show_map_event(PackagePlayer& player, const LanguageTable& language);
    void setup_briefing(PackagePlayer& player, const LanguageTable& language);

    Career* career_ = nullptr;
    size_t map_index_ = 0;
    uint32_t briefing_event_ = 0;
    std::optional<CareerStart> start_;
    bool skip_prolog_ = false;
    std::optional<uint32_t> dialog_;
    int dialog_count_ = 0;
    std::optional<Screen> accept_part();

    CareerShop shop_;
    std::vector<PartPackage> packages_;
    BrandPage brands_;
    bool keep_choice_ = false;  // the shop comes back with the same row and level
    std::optional<uint32_t> question_;
    bool shop_changed_ = false;
    bool save_requested_ = false;
    bool finale_told_ = false;  // die Meldung kommt einmal, nicht nach jedem Zurück aus der Rangliste
};

}  // namespace nfsu::frontend
