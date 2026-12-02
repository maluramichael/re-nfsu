#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "frontend/feng_package.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "frontend/track_table.h"

namespace nfsu::frontend {

// Wunsch des Menüs nach außen: dieses Rennen starten (entspricht QuickRace::StartRaceByMode 0x4b5c00
// mit [0x777cc8] = Modus und Einstellungssatz +8 = Strecke, +0xc = rückwärts; Caliko06 frontend_menu.md).
struct RaceRequest {
    RaceMode mode = RaceMode::Circuit;
    int track_id = 0;
    bool reverse = false;
};

enum class MenuKey { Up, Down, Left, Right, Accept, Back };

// Ablauf der Menüs ohne Grafik: Hauptmenü -> Quick Race (Modus) -> Streckenwahl -> RaceRequest.
// Lädt die Pakete aus FrontEnd/FrontB.lzc, Sprachtexte aus Languages/<Sprache>.bin und die
// Streckentabelle aus Global/GLOBALB.BUN.
class FrontEndFlow {
public:
    enum class Screen { MainMenu, ModeSelect, TrackSelect };

    FrontEndFlow(std::vector<FengPackage> packages, LanguageTable language, std::vector<TrackInfo> tracks);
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

private:
    void show(Screen screen);
    void setup_mode_select();
    void setup_track_select();
    void show_track();
    void on_focus_changed();
    void hide_named(const std::string& prefix);
    void on_accept(uint32_t object_hash);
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
};

}  // namespace nfsu::frontend
