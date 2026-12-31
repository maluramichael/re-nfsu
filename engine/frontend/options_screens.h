#pragma once
// OPTIONS auf den Originalpaketen: Rubrikenwahl (MU_OptionsSelector_PC.fng), Einstellungsliste (MU_Options_PC.fng)
// und Tastenbelegung (PC_keyboard_config.fng, PC_joypad_config.fng). Füllt die Pakete aus config/settings, wertet
// die Tasten aus und ändert dabei die Einstellungen; welches Paket läuft, entscheidet FrontEndFlow. Rubriken,
// Zeilen, Texte und Wertfolgen nach Screen_MU_Options_PC und OptionsSelectorScreen
// (docs/frontend/optionen-und-pause.md, Abschnitt Optionen). Im Rennen (set_race) läuft dieselbe Logik auf den Paketen
// des Pausemenüs (MU_PauseOptionsSelector.fng, MU_PauseOptions_PC.fng aus INGAMEB.BUN) mit den Zeilen, die das Original
// dort anbietet (docs/frontend/optionen-und-pause.md, Abschnitt Pausemenü).
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "config/settings.h"
#include "frontend/feng_player.h"
#include "frontend/hud_setup_screen.h"
#include "frontend/language.h"
#include "frontend/menu_key.h"
#include "frontend/menu_mouse.h"
#include "frontend/screen.h"
#include "frontend/trax_screen.h"
#include "game/style_points.h"  // StyleMode

namespace nfsu::frontend {

// Sprachtexte für Funktionen, die es (noch) nicht gibt, und für das Onlinespiel.
constexpr uint32_t kFeatureDisabledText = 0xf3bd7d4e;  // "Sorry, this feature is currently disabled."
constexpr uint32_t kServerDownText = 0xd97a0791;       // "The master server is currently down. Please try again later."

// Rubriken der Liste. Graphics ist der Bildschirm hinter "Configure Graphics Card" mit den Anzeigeeinstellungen
// der Engine (Fenstermodus, Auflösung, Ganzzahl, Ränder). Hud gibt es nur im Pausemenü. SaveLoad leads to the save
// games (load_save_screen.h), Trailers plays a movie.
enum class OptionsCategory { Audio, Camera, Car, Controller, Display, Graphics, Hud, SaveLoad, Trailers };

// The race behind the pause menu, it decides which rows the options have.
struct PausedRace {
    StyleMode mode = StyleMode::Circuit;
    bool free_run = false;
    bool time_limit = false;  // [0x78a300] holds one in a time trial and in every online race (0x4b6501)
    bool one_player = true;   // false: split screen
};

// Was die App nach einer Änderung tun muss.
struct OptionsChanges {
    bool audio = false;          // Lautstärken sofort übernehmen
    bool display = false;        // window mode and size: apply when the graphics page is left
    bool live_display = false;   // integer scaling, borders and VSync apply at once
    bool save = false;           // Einstellungen des Menüs speichern: im Profil, ohne Profil in nfsu.ini
    bool songs = false;          // hand the song list to the music
    std::optional<int> preview;  // EA Trax: play this song now
    bool preview_end = false;    // EA Trax left: on with the list
};

class OptionsScreens {
public:
    // settings gehört dem Aufrufer; ohne gilt eine eigene Kopie mit den Vorgaben.
    void set_settings(Settings* settings) { external_ = settings; }
    Settings& settings() { return external_ ? *external_ : own_; }
    const Settings& settings() const { return external_ ? *external_ : own_; }
    // Pause menu instead of main menu. Back from the selection gives Screen::MainMenu there too (= leave the options).
    void set_race(const PausedRace& race) { race_ = race; }
    // The race camera is inside the car: only then Display has "Rearview Mirror" (0x4c1f27..0x4c1f43).
    void set_mirror_row(bool shown) { mirror_row_ = shown; }

    // SAVE/LOAD needs a loaded profile, TRAILERS a trailer in the folder; else both report "disabled".
    void set_saves(bool possible) { saves_ = possible; }
    void find_trailers(const std::string& movie_folder);
    // Movie name without folder and ending the player chose.
    std::optional<std::string> take_trailer();
    void open_trailers();  // the next setup shows the list of trailers
    // SAVE/LOAD left for Screen::LoadSave: with "Save" or with "Load".
    bool save_chosen() const { return row_ == 0; }
    // Options of the profile just loaded.
    void set_options(const GameOptions& options);

    const char* package(Screen screen) const;
    // Nach dem Laden des Pakets: Texte, Werte und Fokus setzen.
    void setup(Screen screen, PackagePlayer& player, const LanguageTable& language);
    // Taste: Zielbildschirm (auch derselbe, dann wird neu geladen) oder nullopt.
    std::optional<Screen> press(Screen screen, MenuKey key, PackagePlayer& player, const LanguageTable& language);
    // Mouse: the entry or row under the pointer is selected; for a click the key that does the same.
    std::optional<MenuKey> point(Screen screen, const MenuMouse& mouse, PackagePlayer& player,
                                 const LanguageTable& language);
    // Meldung für GenericOKDialogMedium.fng.
    std::optional<uint32_t> take_dialog();
    // Zwei-Knopf-Rückfrage (GenericDialog.fng): vor einer Einstellung, die einen Neustart braucht (Renderer), und
    // vor Default Settings. answer_question(true) übernimmt den neuen Wert, false lässt den alten stehen.
    std::optional<std::u16string> take_question();
    void answer_question(bool yes);
    OptionsChanges take_changes();
    // Beim Öffnen aus dem Hauptmenü: oben anfangen.
    void reset();

    OptionsCategory category() const { return category_; }
    // Tastenbelegung: wartet auf eine Taste bzw. einen Joystick-Eingang.
    bool capturing() const { return capturing_; }
    bool joypad_tab() const { return joypad_; }
    void capture_key(int virtual_key, PackagePlayer& player);
    void capture_joy(const JoyInput& input, PackagePlayer& player);
    void cancel_capture(PackagePlayer& player);

    // The songs of the EA TRAX screen, by number. Those with a file come from the music folder: the screen then changes
    // GameOptions::own_songs.
    void set_songs(std::vector<SongText> songs);
    const TraxScreen& trax() const { return trax_; }

    int selected_row() const { return row_; }

private:
    enum class Kind { Choice, Volume, Knob, Action };
    // Was eine Zeile ändert bzw. öffnet. None: gibt es nicht, die Zeile meldet "disabled".
    enum class Setting {
        None,
        Volume,
        DriveCamera,
        JumpCamera,
        Transmission,
        StabilityControl,
        Vibration,
        ShiftAssist,
        Damage,
        ControllerSetup,
        SecondControllerSetup,
        TrackMap,
        SpeedUnits,
        ConfigureGraphics,
        SetupHud,
        Gauges,
        Position,
        LeaderBoard,
        LapInfo,
        SplitTime,
        Score,
        Mirror,
        WindowMode,
        IntegerScale,
        Borders,
        VSync,
        Renderer,
        ConfigureWindow,
        SaveGame,
        LoadGame,
        Trailer,
    };
    struct Row {
        std::u16string label;
        std::u16string value;
        Kind kind = Kind::Choice;
        Setting setting = Setting::None;
        int level = 0;      // Volume: 0..10 Balken, Knob: 0..max
        int max = 0;        // Knob
        int slider = 0;     // Knob: Nummer von SliderBase_n und Slider_n im Paket
        size_t volume = 0;  // Setting::Volume: Regler (VolumeKind)

        bool available() const { return setting != Setting::None; }
    };

    std::vector<Row> rows(const LanguageTable& language) const;
    bool in_drag() const { return race_ && race_->mode == StyleMode::Drag; }
    void change(const Row& row, int step);
    void setup_selector(PackagePlayer& player) const;
    bool available(int category) const;
    void setup_list(PackagePlayer& player, const LanguageTable& language);
    void show_list(PackagePlayer& player, const LanguageTable& language);
    void focus_row(PackagePlayer& player, int row);
    void setup_controls(PackagePlayer& player) const;
    void show_controls(PackagePlayer& player);
    ControlBindings& bindings();  // of the player whose controls are open
    void show_binding(PackagePlayer& player, int row, int column);
    std::string controls_hint() const;
    void select_entry(PackagePlayer& player, int entry);
    std::optional<MenuKey> point_selector(const MenuMouse& mouse, PackagePlayer& player);
    std::optional<MenuKey> point_list(const MenuMouse& mouse, PackagePlayer& player, const LanguageTable& language);
    std::optional<MenuKey> point_controls(const MenuMouse& mouse, PackagePlayer& player);
    std::optional<Screen> press_selector(MenuKey key, PackagePlayer& player);
    std::optional<Screen> accept_row(const Row& row);
    std::optional<Screen> press_list(MenuKey key, PackagePlayer& player, const LanguageTable& language);
    SongList& trax_list();
    void keep_own_song();
    std::optional<Screen> press_trax(MenuKey key, PackagePlayer& player, const LanguageTable& language);
    std::optional<Screen> press_hud_setup(MenuKey key, PackagePlayer& player, const LanguageTable& language);
    void setup_graphics(PackagePlayer& player);
    void show_graphics(PackagePlayer& player);
    std::optional<Screen> press_graphics(MenuKey key, PackagePlayer& player);
    void step_details(int step);
    void step_resolution(int step);
    std::optional<MenuKey> point_graphics(const MenuMouse& mouse, PackagePlayer& player);
    void setup_customize(PackagePlayer& player);
    void show_customize(PackagePlayer& player);
    std::optional<Screen> press_customize(MenuKey key, PackagePlayer& player);
    std::optional<MenuKey> point_customize(const MenuMouse& mouse, PackagePlayer& player);
    std::optional<Screen> press_controls(MenuKey key, PackagePlayer& player);

    Settings own_;
    Settings* external_ = nullptr;
    OptionsCategory category_ = OptionsCategory::Audio;
    int selected_ = 0;  // Eintrag der Rubrikenwahl
    int row_ = 0;       // Zeile der Liste bzw. Aktion der Belegung (-1: Reiter)
    int column_ = 0;    // Belegung: erste oder zweite Taste
    bool joypad_ = false;
    bool second_player_ = false;  // the controls open are those of player 2 (split screen)
    bool capturing_ = false;
    std::optional<PausedRace> race_;  // empty: the main menu
    bool mirror_row_ = false;
    bool saves_ = false;
    std::vector<size_t> trailers_;  // indices into kTrailers
    std::optional<std::string> trailer_;
    std::optional<uint32_t> dialog_;
    std::optional<render::Backend> pending_renderer_;
    bool pending_default_ = false;
    bool question_sent_ = false;
    OptionsChanges changes_;
    TraxScreen trax_;
    std::vector<std::string> own_files_;  // music folder, empty: the songs of the game
    SongList own_list_;                   // its songs, built when the screen opens
    HudSetupScreen hud_setup_;
    int graphics_row_ = 0;
    int customize_row_ = 0;
    Screen graphics_back_ = Screen::OptionsList;
    int graphics_back_row_ = 0;
    OptionsCategory graphics_back_category_ = OptionsCategory::Display;
    Screen customize_back_ = Screen::OptionsGraphics;
    int customize_back_row_ = 0;
    OptionsCategory customize_back_category_ = OptionsCategory::Display;
};

}  // namespace nfsu::frontend
