#pragma once
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "assets/character_roster.h"
#include "core/race_time.h"
#include "frontend/career_screens.h"
#include "frontend/credits_screen.h"
#include "frontend/feng_package.h"
#include "frontend/feng_player.h"
#include "frontend/garage_screens.h"
#include "frontend/language.h"
#include "frontend/load_save_screen.h"
#include "frontend/magazine_screen.h"
#include "frontend/menu_bar.h"
#include "frontend/menu_car.h"
#include "frontend/menu_key.h"
#include "frontend/menu_mouse.h"
#include "frontend/menu_requests.h"
#include "frontend/online_screens.h"
#include "frontend/options_screens.h"
#include "frontend/profile_screens.h"
#include "frontend/rank_screen.h"
#include "frontend/reward_screens.h"
#include "frontend/screen.h"
#include "frontend/song_chyron.h"
#include "frontend/stats_screen.h"
#include "frontend/track_table.h"

namespace nfsu::frontend {

// Ablauf der Menüs ohne Grafik: Hauptmenü -> Quick Race (Modus) -> Autowahl (mit Tuning) -> Streckenwahl ->
// Rennoptionen -> RaceRequest (quick_race_flow.cpp). Autowahl und Tuning sind eigene Bildschirme auf den
// Originalpaketen: das Spiel baut die Listen dort im Code (MU_QuickRaceCarSelect, MU_GaragePerformanceTuner); hier
// wechseln die Pfeiltasten Auto, Pfad und Stufe. Lädt die Pakete aus FrontEnd/FrontB.lzc, Sprachtexte aus
// Languages/<Sprache>.bin und die Streckentabelle aus Global/GLOBALB.BUN.
class FrontEndFlow {
public:
    using Screen = frontend::Screen;

    FrontEndFlow(std::vector<FengPackage> packages, LanguageTable language, std::vector<TrackInfo> tracks,
                 std::vector<MenuCar> cars = {});
    static FrontEndFlow load(const std::string& data_dir, const std::string& language = "English");

    void press(MenuKey key);
    // Mouse, once per frame. A moving pointer selects, a click does what the key for it would do (press).
    // fonts: to measure the texts that are buttons.
    void point(const MenuPointer& pointer, const std::vector<Font>* fonts);
    // Anzahl der Tasten bisher (Leerlauf der Kamera, scene/fe_scene.h FeIdleOrbit).
    unsigned presses() const { return presses_; }
    void update(float dt_ms);

    Screen screen() const { return screen_; }
    const PackagePlayer& player() const { return *player_; }
    // Hintergrundpaket unter dem Bildschirm oder nullptr. Das Spiel legt MU_HorizontalBrowserBack.fng unter
    // Bildschirme mit Merker 1 in der Registry 0x6f94d8 (Caliko06 gameflow.md Abschnitt 4); im Abbild von
    // Speed.exe hat MU_QuickRaceTrackSelect.fng dort Merker 1, MU_QuickRaceModeSelect.fng Merker 0.
    const PackagePlayer* background() const { return background_.get(); }
    // Zweites Hintergrundpaket darüber (Leiste der Garage) oder nullptr.
    const PackagePlayer* middle() const { return middle_.get(); }
    // Bar with BACK, NEXT and QUIT (menu_bar.h) or nullptr.
    const PackagePlayer* bar() const { return bar_ ? &bar_->player() : nullptr; }
    // Meldungsfenster über dem Bildschirm oder nullptr. Meldungen (GenericOKDialogMedium.fng, GenericOKDialog.fng)
    // schließen Annehmen und Zurück; Rückfragen mit zwei Knöpfen (GenericDialog.fng) wählen links und rechts.
    const PackagePlayer* dialog() const { return dialog_.get(); }
    // Neues Lied: Einblendung (song_chyron.h) über dem Menü.
    void show_song(const std::string& title, const std::string& artist) { chyron_.show(title, artist); }
    const PackagePlayer* chyron() const { return chyron_.player(); }
    const LanguageTable& language() const { return language_; }
    RaceMode mode() const { return mode_; }
    // Strecken des gewählten Modus (Maske +0x74) mit Namen im Sprachtext.
    const std::vector<TrackEntry>& track_entries() const { return track_entries_; }
    int track_id() const { return track_entries_.empty() ? 0 : track_entries_[track_index_].id; }
    bool reverse() const { return !track_entries_.empty() && track_entries_[track_index_].reverse; }
    // Choices of a mode: those of the profile, without a career (test switches) the menu's own.
    QuickRaceSettings& quick_race();
    const QuickRaceSettings& quick_race() const;
    const std::vector<QuickRaceStage>& series() const { return series_; }

    std::optional<RaceRequest> take_race_request();
    // Töne seit dem letzten Aufruf, in der Reihenfolge der Tasten.
    std::vector<UiSound> take_ui_sounds() { return std::exchange(sounds_, {}); }

    // Cues of the original's menu speech since the last call (audio/speech.h), "leave" where the screen changed.
    std::vector<std::string> take_speech_cues() { return std::exchange(speech_, {}); }

    // Karriere (game/career.h, career_screens.h). Ohne Karriere hat GO UNDERGROUND kein Ziel.
    void set_career(Career* career) {
        career_.set_career(career);
        if (career) career->set_cover_data(covers_);
        if (career) career->set_part_database(garage_.part_database());  // Rufsterne der Turniere
    }
    // Spielerprofile (game/profiles.h, profile_screens.h), nach set_career aufrufen. Ist noch keins geladen, beginnt
    // das Menü mit USER PROFILE (Startfolge des Originals: ... LS_Splash_PC, MU_UG_NewOrLoad_PC2, Tabelle 0x6fa1a4);
    // Zurück im Hauptmenü meldet nach Rückfrage wieder ab. Ohne diesen Aufruf gibt es keine Profile.
    void set_profiles(Profiles* profiles);
    // Namenseingabe: true, solange Zeichen (type_char) statt Menütasten zählen; links/rechts bewegen die Schreibmarke.
    bool typing() const {
        return !dialog_ && ((screen_ == Screen::Profile && profiles_.typing()) ||
                            (screen_ == Screen::LoadSave && load_save_.typing()) || online_.typing());
    }
    void type_char(char c);
    bool take_quit_request() { return std::exchange(quit_, {}); }
    // Rückfrage mit zwei Knöpfen offen (GenericDialog.fng).
    bool asking() const { return question_ != Question::None; }
    const ProfileScreens& profile_screens() const { return profiles_; }
    const CareerScreens& career_screens() const { return career_; }
    const CreditsScreen& credits() const { return credits_; }
    const RankScreen& rank() const { return rank_; }
    const StatsScreen& stats() const { return stats_; }
    const MagazineScreen& magazines() const { return magazines_; }
    // Kameraeinstellung der offenen Titelseite, sonst nullptr. Dann liegt background() hinter dem Auto.
    const CoverPose* cover_pose() const;
    std::optional<CareerStart> take_career_start() { return career_.take_start(); }
    std::optional<MenuMovie> take_movie_request() { return std::exchange(movie_, std::nullopt); }
    bool take_save_request() {
        const bool career = career_.take_save_request(), garage = garage_.take_save_request(), asked = save_;
        save_ = false;
        return career || garage || asked;
    }
    // Entwicklerschalter [0x735e74] des Originals: GO UNDERGROUND legt die Karriere ohne Prolog an (Tests, -event-id).
    void set_skip_prolog(bool skip) { career_.set_skip_prolog(skip); }
    void open_underground_menu();                       // nach einem Karriererennen (0x4ab670, Fall 6)
    void open_career_garage();                          // after the movie of the first visit
    void open_briefing(uint32_t event);                 // after the movie the map showed before it
    void open_mode_list(const std::string& explainer);  // after eng_drag or drift
    const std::string& career_start_car() const { return career_start_car_; }
    uint32_t map_event() const { return career_.map_event(); }  // gewähltes Event der Karte, 0 = keins

    // OPTIONS (options_screens.h). settings gehört dem Aufrufer.
    void set_settings(Settings* settings) { options_.set_settings(settings); }
    OptionsChanges take_option_changes() { return options_.take_changes(); }
    void set_songs(std::vector<SongText> songs) { options_.trax().set_songs(std::move(songs)); }
    const OptionsScreens& options() const { return options_; }
    // OPTIONS, TRAILERS: the movie the player chose; the app plays it and comes back with open_trailers().
    std::optional<std::string> take_trailer() { return options_.take_trailer(); }
    void open_trailers();

    // PLAY ONLINE (online_screens.h). The app tells every frame what there is and takes what the player wants.
    void set_online(OnlineView view) { online_.set_view(std::move(view)); }
    std::vector<OnlineRequest> take_online_requests() { return online_.take_requests(); }
    void open_online();                    // after a race between games
    void online_failed(uint32_t message);  // hosting, joining or the room came to an end
    CarPartChoices ride_parts() const;     // of the chosen car, from CUSTOMIZE RIDE
    const LoadSaveScreen& load_save() const { return load_save_; }
    // Tastenbelegung: die nächste Taste bzw. den nächsten Joystick-Eingang annehmen.
    bool capturing() const { return screen_ == Screen::OptionsControls && options_.capturing(); }
    void capture_key(int virtual_key) { options_.capture_key(virtual_key, *player_); }
    void capture_joy(const JoyInput& input) { options_.capture_joy(input, *player_); }

    // Autowahl, Tuning und Garage zeigen das gewählte Auto in 3D hinter dem Paket.
    bool shows_car() const {
        return screen_ == Screen::CarSelect || screen_ == Screen::Tuning || screen_ == Screen::RideSelect ||
               screen_ == Screen::Garage || screen_ == Screen::UgChooseCar || screen_ == Screen::UgReward;
    }
    const std::string& car() const;
    // Auto und Optikteile im Hintergrund: gewähltes Auto, Karriereauto oder leer (Hauptmenü).
    std::string shown_car() const;
    CarPartChoices shown_parts() const;
    GarageScreens& garage() { return garage_; }
    const GarageScreens& garage() const { return garage_; }
    const RewardScreens& reward() const { return reward_; }
    // The part of the car the camera looks at.
    GarageView car_view() const {
        return screen_ == Screen::Garage     ? garage_.view()
               : screen_ == Screen::UgReward ? reward_.view()
                                             : GarageView::Orbit;
    }
    const std::array<int, 11>& levels() const { return levels_; }
    int tuning_row() const { return tuning_row_; }

private:
    void show(Screen screen);
    void setup_bar();
    void press_bar(BarAction action);
    void point_dialog(const MenuMouse& mouse);
    std::optional<MenuKey> point_screen(const MenuMouse& mouse);
    std::optional<MenuKey> point_buttons(const MenuMouse& mouse);
    void point_parts(const MenuMouse& mouse);
    void ask_quit();
    void cue_speech(const std::string& package);
    bool in_career() const;
    void setup_mode_select();
    void movie_before_the_briefing();
    void play_tutorial();
    void setup_track_select();
    void show_track();
    void show_track_length();
    void show_series();
    void move_track(int step);
    void accept_track();
    void leave_track_select();
    void start_quick_race();
    Screen after_car() const;
    void setup_race_options();
    void show_race_options();
    void step_race_option(int step);
    std::optional<MenuKey> point_race_options(const MenuMouse& mouse);
    const TrackInfo* track_info() const;
    std::u16string best_time_text() const;
    void setup_garage_back();
    UpgradeSpec shown_upgrades() const;
    void show_performance();
    void open_garage(const std::string& car, bool career_mode);
    void garage_result(GarageScreens::Result result);
    void show_map_track();
    void show_car();
    void show_garage_name();
    void setup_car_list();
    void step_car(int dx);
    bool car_open(const MenuCar& car) const;
    bool track_locked() const;
    void open_career_dialog();
    void setup_magazine();
    void close_magazine();
    bool open_reward();
    void press_reward(MenuKey key);
    void take_reward();
    void press_magazines(MenuKey key);
    void open_cover(int slot);
    void setup_cover();
    void open_dialog(uint32_t message, bool question);
    // Rückfrage mit OK und Cancel (GenericDialog.fng), Fokus auf Cancel wie im Original.
    enum class Question { None, DeleteProfile, LogOut, Quit, Garage, Reward, LoadSave, Series };
    void open_question(Question question, const std::u16string& text);
    void press_dialog(MenuKey key);
    void press_profile(MenuKey key);
    void open_load_save(bool saving);
    void press_load_save(MenuKey key);
    void load_save_result(const LoadSaveScreen::Outcome& outcome);
    void reset_career_state();
    void profile_result(const ProfileScreens::Outcome& outcome);
    std::u16string text_of(uint32_t label) const;
    void press_options(MenuKey key);
    void press_online(MenuKey key);
    void online_result(const OnlineScreens::Outcome& outcome);
    void show_main_description();
    void show_tuning();
    void change_level(int step);
    void on_focus_changed();
    void on_accept(uint32_t object_hash);
    void handle_notifications();
    int object(const char* name) const;

    std::vector<FengPackage> packages_;
    SongChyron chyron_;
    LanguageTable language_;
    std::vector<TrackInfo> tracks_;
    std::unique_ptr<PackagePlayer> player_;
    std::unique_ptr<PackagePlayer> background_;
    std::unique_ptr<PackagePlayer> middle_;
    std::unique_ptr<PackagePlayer> dialog_;
    std::unique_ptr<MenuBar> bar_;
    unsigned presses_ = 0;
    Screen screen_ = Screen::MainMenu;
    RaceMode mode_ = RaceMode::Circuit;
    std::vector<std::pair<int, RaceMode>> mode_buttons_;  // Objekt Mode_N -> Modus
    std::vector<TrackEntry> track_entries_;
    size_t track_index_ = 0;
    QuickRaceSettings own_quick_race_;
    std::vector<QuickRaceStage> series_;  // tracks chosen so far in the mode with several tracks
    bool decimal_comma_ = false;          // all languages but English and Korean (0x4ba7b0)
    TimeStyle time_style_ = TimeStyle::Points;
    std::optional<RaceRequest> request_;
    std::vector<UiSound> sounds_;
    std::vector<std::string> speech_;
    std::string spoken_screen_;  // what the last cues were made for
    std::vector<MenuCar> cars_;
    size_t car_index_ = 0;
    std::vector<size_t> choosable_;  // indices into cars_: what the open list of cars offers
    std::array<int, 11> levels_{};
    int tuning_row_ = 0;
    std::array<std::u16string, 9> tuning_labels_{};  // Pfadnamen aus dem Paket (Upgrade_N)
    bool tuning_labels_ready_ = false;
    CareerScreens career_;
    OptionsScreens options_;
    GarageScreens garage_;
    std::shared_ptr<const CarRatings> ratings_;  // for the bars, shared with garage_
    ProfileScreens profiles_;
    LoadSaveScreen load_save_;
    OnlineScreens online_;
    bool online_car_ = false;  // the car selection was opened from PLAY ONLINE
    CreditsScreen credits_;
    RankScreen rank_;
    StatsScreen stats_;
    Screen stats_from_ = Screen::MainMenu;  // dorthin geht Zurück aus STATISTICS
    MagazineScreen magazines_;
    RewardScreens reward_;
    std::optional<MenuMovie> movie_;
    std::shared_ptr<const MagazineCoverData> covers_;
    MagazineCover cover_;  // offene Titelseite
    CharacterRoster roster_;
    bool finale_dialog_ = false;  // das offene Fenster ist die Meldung nach dem Finale: danach die Rangliste
    Question question_ = Question::None;
    std::string question_profile_;  // Name der Löschfrage
    bool quit_ = false;
    bool save_ = false;
    bool garage_career_ = false;    // Garage aus der Karriere (sonst CUSTOMIZE RIDE)
    std::string career_start_car_;  // CarTypeInfo-Index 2 (Überspring-Pfad 0x4b3513: Career::BuyCar(2))
    int career_start_price_ = 0;
};

}  // namespace nfsu::frontend
