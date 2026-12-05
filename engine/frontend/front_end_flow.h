#pragma once
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "frontend/feng_package.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "frontend/track_table.h"

namespace nfsu {
class Career;
}

namespace nfsu::frontend {

// Wunsch des Menüs nach außen: dieses Rennen starten (entspricht QuickRace::StartRaceByMode 0x4b5c00
// mit [0x777cc8] = Modus und Einstellungssatz +8 = Strecke, +0xc = rückwärts; Caliko06 frontend_menu.md).
struct RaceRequest {
    RaceMode mode = RaceMode::Circuit;
    int track_id = 0;
    bool reverse = false;
    std::string car;                // CarTypeInfo-Name, leer = Vorgabe
    std::array<int, 11> levels{};   // Leistungsstufe 0..3 je Pfad (UpgradeSpec::level)
};

// Wunsch des Menüs nach einem Karriererennen (Briefing EASY/MEDIUM/HARD, Start 0x4c5df0).
struct CareerStart {
    uint32_t event_id = 0;
    int difficulty = 1;
};

// Customize: Taste für "Customize Car" in der Autowahl (im Spiel JOY_EVENT_FENG_BUTTON1).
enum class MenuKey { Up, Down, Left, Right, Accept, Back, Customize };

// Auto der Autowahl: Ordnername (CarTypeInfo +0) und Anzeigename (Hersteller +0xc0 und Name).
struct MenuCar {
    std::string name;
    std::string label;
};

// Ablauf der Menüs ohne Grafik: Hauptmenü -> Quick Race (Modus) -> Streckenwahl -> Autowahl (mit Tuning) ->
// RaceRequest. Autowahl und Tuning sind eigene Bildschirme auf den Originalpaketen: das Spiel baut die Listen dort im
// Code (MU_QuickRaceCarSelect, MU_GaragePerformanceTuner); hier wechseln die Pfeiltasten Auto, Pfad und Stufe.
// Lädt die Pakete aus FrontEnd/FrontB.lzc, Sprachtexte aus Languages/<Sprache>.bin und die
// Streckentabelle aus Global/GLOBALB.BUN.
class FrontEndFlow {
public:
    // UgMenu/UgMap/UgBriefing: Karriere (MU_UG_UndergroundMenu, MU_UG_MapScreen, MU_UG_EventBriefing).
    enum class Screen { MainMenu, ModeSelect, TrackSelect, CarSelect, Tuning, UgMenu, UgMap, UgBriefing };

    FrontEndFlow(std::vector<FengPackage> packages, LanguageTable language, std::vector<TrackInfo> tracks,
                 std::vector<MenuCar> cars = {});
    static FrontEndFlow load(const std::string& data_dir, const std::string& language = "English");

    void press(MenuKey key);
    void update(float dt_ms);

    Screen screen() const { return screen_; }
    const PackagePlayer& player() const { return *player_; }
    // Hintergrundpaket unter dem Bildschirm oder nullptr. Das Spiel legt MU_HorizontalBrowserBack.fng unter
    // Bildschirme mit Merker 1 in der Registry 0x6f94d8 (Caliko06 gameflow.md Abschnitt 4); im Abbild von
    // Speed.exe hat MU_QuickRaceTrackSelect.fng dort Merker 1, MU_QuickRaceModeSelect.fng Merker 0.
    const PackagePlayer* background() const { return background_.get(); }
    const LanguageTable& language() const { return language_; }
    RaceMode mode() const { return mode_; }
    // Strecken des gewählten Modus (Maske +0x74) mit Namen im Sprachtext.
    const std::vector<int>& track_ids() const { return track_ids_; }
    int track_id() const { return track_ids_.empty() ? 0 : track_ids_[track_index_]; }

    std::optional<RaceRequest> take_race_request();

    // Karriere (game/career.h). Ohne Karriere hat GO UNDERGROUND kein Ziel.
    void set_career(Career* career) { career_ = career; }
    std::optional<CareerStart> take_career_start();
    bool take_save_request();         // SAVE im Knotenpunkt
    void open_underground_menu();     // nach einem Karriererennen (0x4ab670, Fall 6)
    const std::string& career_start_car() const { return career_start_car_; }
    uint32_t map_event() const;       // gewähltes Event der Karte, 0 = keins

    // Autowahl und Tuning zeigen das gewählte Auto in 3D hinter dem Paket.
    bool shows_car() const { return screen_ == Screen::CarSelect || screen_ == Screen::Tuning; }
    const std::string& car() const;
    const std::array<int, 11>& levels() const { return levels_; }
    int tuning_row() const { return tuning_row_; }

private:
    void show(Screen screen);
    void setup_mode_select();
    void setup_track_select();
    void show_track();
    void setup_garage_back();
    void show_car();
    void show_tuning();
    void change_level(int step);
    void on_focus_changed();
    void hide_named(const std::string& prefix);
    void on_accept(uint32_t object_hash);
    void go_underground();
    void setup_ug_menu();
    void setup_ug_map();
    void show_map_event();
    void setup_ug_briefing();
    void set_text(const char* object_name, const std::u16string& text);
    std::u16string label(const std::string& name) const;  // Sprachtext nach Labelname, sonst der Name
    void handle_notifications();
    int object(const char* name) const;

    std::vector<FengPackage> packages_;
    LanguageTable language_;
    std::vector<TrackInfo> tracks_;
    std::unique_ptr<PackagePlayer> player_;
    std::unique_ptr<PackagePlayer> background_;
    Screen screen_ = Screen::MainMenu;
    RaceMode mode_ = RaceMode::Circuit;
    std::vector<std::pair<int, RaceMode>> mode_buttons_;  // Objekt Mode_N -> Modus
    std::vector<int> track_ids_;
    size_t track_index_ = 0;
    std::vector<int> thumbs_;  // track_thumb-Objekte der Vorschaureihe, von links nach rechts
    std::optional<RaceRequest> request_;
    std::vector<MenuCar> cars_;
    size_t car_index_ = 0;
    std::array<int, 11> levels_{};
    int tuning_row_ = 0;
    std::array<std::u16string, 9> tuning_labels_{};  // Pfadnamen aus dem Paket (Upgrade_N)
    bool tuning_labels_ready_ = false;
    Career* career_ = nullptr;
    std::string career_start_car_;    // CarTypeInfo-Index 2 (Überspring-Pfad 0x4b3513: Career::BuyCar(2))
    size_t map_index_ = 0;
    uint32_t briefing_event_ = 0;
    std::optional<CareerStart> career_start_;
    bool save_requested_ = false;
};

}  // namespace nfsu::frontend
