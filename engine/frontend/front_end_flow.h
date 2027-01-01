#pragma once
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "assets/car_presets.h"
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
#include "frontend/splash_screen.h"
#include "frontend/stats_screen.h"
#include "frontend/track_table.h"
#include "frontend/tuning_page.h"

namespace nfsu::frontend {

// Flow of the menus without graphics: main menu -> quick race (mode) -> car selection (with tuning) -> tracks -> race
// options -> RaceRequest (quick_race_flow.cpp). The lists of cars and upgrades are built in code, as in the original
// (MU_QuickRaceCarSelect, MU_GaragePerformanceTuner). Loads the packages from FrontEnd/FrontB.lzc, the texts from
// Languages/<language>.bin and the track table from Global/GLOBALB.BUN.
class FrontEndFlow {
public:
    using Screen = frontend::Screen;

    FrontEndFlow(std::vector<FengPackage> packages, LanguageTable language, std::vector<TrackInfo> tracks,
                 std::vector<MenuCar> cars = {});
    static FrontEndFlow load(const std::string& data_dir, const std::string& language = "English");

    void press(MenuKey key);
    // Mouse, once per frame: moving selects, a click does what its key would do. fonts: to measure button texts.
    void point(const MenuPointer& pointer, const std::vector<Font>* fonts);
    unsigned presses() const { return presses_; }  // keys so far (scene/fe_scene.h FeIdleOrbit)
    void update(float dt_ms);

    Screen screen() const { return screen_; }
    const PackagePlayer& player() const { return *player_; }
    // Package below the screen or nullptr (mark 1 in the registry 0x6f94d8, Caliko06 gameflow.md section 4).
    const PackagePlayer* background() const { return background_.get(); }
    // A loaded FEng package by file name, e.g. PC_ContextHelp.fng; nullptr if missing.
    const FengPackage* package(const std::string& name) const { return find_package(packages_, name); }
    const PackagePlayer* middle() const { return middle_.get(); }  // above it (the bar of the garage) or nullptr
    // Bar with BACK, NEXT and QUIT (menu_bar.h) or nullptr.
    const PackagePlayer* bar() const { return bar_ ? &bar_->player() : nullptr; }
    // Window over the screen or nullptr: a message (Accept and Back close it) or a question (Left and Right choose).
    const PackagePlayer* dialog() const { return dialog_.get(); }
    // One-time "Driver Profile" dialog of the main menu (0x4b325a): Create Profile / Load Profile.
    void show_driver_profile_prompt();
    void show_notice(const std::u16string& text);                 // GenericOKDialog.fng notice, e.g. renderer fallback
    void show_song(const SongText& song) { chyron_.show(song); }  // new song (song_chyron.h)
    const PackagePlayer* chyron() const { return song_waits() ? nullptr : chyron_.player(); }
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
    std::vector<UiSound> take_ui_sounds() { return std::exchange(sounds_, {}); }  // since the last call, in order
    // Cues of the original's menu speech since the last call (audio/speech.h), "leave" where the screen changed.
    std::vector<std::string> take_speech_cues() { return std::exchange(speech_, {}); }

    void set_career(Career* career);  // without one GO UNDERGROUND leads nowhere (career_screens.h)
    // Player profiles (game/profiles.h, profile_screens.h), call after set_career. With none loaded the menu begins
    // with USER PROFILE (0x6fa1a4), Back in the main menu logs off after a question. Without the call: no profiles.
    void set_profiles(Profiles* profiles);
    void open_splash();   // the title page before the open screen, call after set_profiles (splash_screen.h)
    bool typing() const;  // name entry: characters (type_char) count instead of menu keys
    void type_char(char c);
    bool take_quit_request() { return std::exchange(quit_, {}); }
    // The window shall close: asks "QUIT TO WINDOWS ?", a name or key being entered is dropped. false: a window is open
    // already (also this question), nothing was asked and the program ends.
    [[nodiscard]] bool request_window_close();
    bool asking() const { return question_ != Question::None; }  // a question is open (GenericDialog.fng)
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
    bool take_save_request();
    // Entwicklerschalter [0x735e74] des Originals: GO UNDERGROUND legt die Karriere ohne Prolog an (Tests, -event-id).
    void set_skip_prolog(bool skip) { career_.set_skip_prolog(skip); }
    void open_underground_menu();                       // nach einem Karriererennen (0x4ab670, Fall 6)
    void open_career_garage();                          // after the movie of the first visit
    void open_briefing(uint32_t event);                 // after the movie the map showed before it
    void open_mode_list(const std::string& explainer);  // after eng_drag or drift
    const std::string& career_start_car() const { return career_start_car_; }
    uint32_t map_event() const { return career_.map_event(); }  // gewähltes Event der Karte, 0 = keins

    void set_settings(Settings* settings) { options_.set_settings(settings); }  // for OPTIONS, the caller owns them
    OptionsChanges take_option_changes() { return options_.take_changes(); }
    void set_songs(std::vector<SongText> songs) { options_.set_songs(std::move(songs)); }
    const OptionsScreens& options() const { return options_; }
    // OPTIONS, TRAILERS: the movie the player chose; the app plays it and comes back with open_trailers().
    std::optional<std::string> take_trailer() { return options_.take_trailer(); }
    void open_trailers();

    // PLAY ONLINE (online_screens.h). The app tells every frame what there is and takes what the player wants.
    OnlineScreens& online() { return online_; }
    void open_online();                    // after a race between games
    void online_failed(uint32_t message);  // hosting, joining or the room came to an end
    // What the chosen car of the lists drives with: its look and its performance parts.
    CarPartChoices ride_parts() const;
    UpgradeSpec ride_upgrades() const;
    int ride_turbo_brand() const;                     // Career::turbo_brand or Garage::turbo_brands, 0 = none
    size_t car_choice() const { return car_index_; }  // entry of the lists, two can be the same model
    const LoadSaveScreen& load_save() const { return load_save_; }
    // Tastenbelegung: die nächste Taste bzw. den nächsten Joystick-Eingang annehmen.
    bool capturing() const { return screen_ == Screen::OptionsControls && options_.capturing(); }
    void capture_key(int virtual_key) { options_.capture_key(virtual_key, *player_); }
    void capture_joy(const JoyInput& input) { options_.capture_joy(input, *player_); }

    bool shows_car() const;  // car selection, tuning and garage show the chosen car in 3D behind the package
    const std::string& car() const;
    // Car in the background with its parts and brake disc (0 stock): chosen or career car, empty in the main menu.
    std::string shown_car() const;
    CarPartChoices shown_parts() const;
    std::optional<CarSlot> tried_part() const;  // of the garage or a reward page (RideInfo+0x71c, 0x504450)
    // The FE_SKYLINE preset of Screen_MU_UG_NewOrLoad_PC2 0x417700 and the first Screen_MU_Main_PC 0x4b2c30,
    // built from PresetRide (FrontB 0x30220). nullptr without the preset row.
    const CarPreset* showroom_preset() const { return showroom_ ? &*showroom_ : nullptr; }
    int shown_brake_level() const;
    int shown_engine_level() const;  // performance level of the engine bay (slot 12) on the car shown
    GarageScreens& garage() { return garage_; }
    const GarageScreens& garage() const { return garage_; }
    const RewardScreens& reward() const { return reward_; }
    GarageView car_view() const;
    const std::array<int, 11>& levels() const { return levels_; }

private:
    void show(Screen screen);
    void setup_screen(Screen screen, Screen from);
    void setup_career_screen(Screen screen);
    void setup_tuning_screen(Screen screen, Screen from);
    void update_bar();
    void press_bar(BarAction action);
    void point_dialog(const MenuMouse& mouse);
    std::optional<MenuKey> point_screen(const MenuMouse& mouse);
    std::optional<MenuKey> point_buttons(const MenuMouse& mouse);
    std::optional<MenuKey> point_parts(const MenuMouse& mouse);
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
    std::vector<QuickRaceRow> option_rows() const;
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
    void show_style();
    void setup_car_list();
    void step_car(int dx);
    bool car_open(const MenuCar& car) const;
    bool offers(const MenuCar& car) const;
    void update_career_car();
    MenuCarKind car_kind() const;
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
    void open_dialog(uint32_t message, bool question = false);
    void open_notice(uint32_t message, uint32_t button_label);          // one button (GenericOKDialog.fng)
    void cue_key(UiSound key);                                          // the sound of a key on the open screen
    void open_question(Question question, const std::u16string& text);  // OK and Cancel, the cursor on Cancel
    void press_dialog(MenuKey key);
    void confirm(Question question);
    void press_profile(MenuKey key);
    void press_splash(MenuKey key);
    bool song_waits() const { return screen_ == Screen::Splash && splash_.locked(); }  // the popup, not the music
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
    void move_tuning(int dx, int dy);
    bool accept_tuning();
    void fit_part();
    void on_focus_changed();
    void cue_press(MenuKey key);
    bool press_own_keys(MenuKey key);
    void press_customize();
    void press_arrow(MenuKey key);
    void press_accept();
    void press_back();
    void on_accept(uint32_t object_hash);
    void accept_main_menu(uint32_t object_hash);
    void accept_mode_select(uint32_t object_hash);
    void accept_career(uint32_t object_hash);
    void accept_car();
    void handle_notifications();
    int object(const char* name) const;

    std::vector<FengPackage> packages_;
    SongChyron chyron_;
    LanguageTable language_;
    std::vector<TrackInfo> tracks_;
    std::unique_ptr<PackagePlayer> player_, background_, middle_, dialog_;
    std::unique_ptr<MenuBar> bar_;
    unsigned presses_ = 0;
    Screen screen_ = Screen::MainMenu;
    RaceMode mode_ = RaceMode::Circuit;
    std::vector<std::pair<int, RaceMode>> mode_buttons_;  // Objekt Mode_N -> Modus
    std::vector<TrackEntry> track_entries_;
    bool split_ = false;                  // split screen, not in the PC original (docs/race/split-screen.md)
    int split_button_ = -1;               // Mode_N that opens the split screen page
    std::optional<SecondCar> first_car_;  // player 1's choice while player 2 chooses
    std::array<int, 11> first_levels_{};  // levels_ of player 1 meanwhile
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
    TuningPage tuning_;
    CareerScreens career_;
    OptionsScreens options_;
    GarageScreens garage_;
    std::shared_ptr<const CarRatings> ratings_;  // for the bars, shared with garage_
    ProfileScreens profiles_;
    SplashScreen splash_;
    LoadSaveScreen load_save_;
    OnlineScreens online_;
    bool online_car_ = false;                // the car selection was opened from PLAY ONLINE
    bool direct_options_ = false;            // Race Options opened directly in the mode list (message 0x9089192b)
    bool profile_new_selected_ = false;      // the Driver Profile dialog asked for Create Profile
    bool dialog_focus_was_create_ = false;   // last dialog answer landed on button1
    bool profile_prompt_was_shown_ = false;  // the one-time Driver Profile prompt of the main menu was opened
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
    std::string question_profile_;                              // Name der Löschfrage
    bool quit_ = false, save_ = false, garage_career_ = false;  // garage_career_: not from CUSTOMIZE RIDE
    bool garage_from_car_select_ = false;  // key C in the quick race car list (Back returns there, 0x4bd0c0)
    std::string career_start_car_;         // CarTypeInfo-Index 2 (Überspring-Pfad 0x4b3513: Career::BuyCar(2))
    int career_start_price_ = 0;
    std::optional<CarPreset> showroom_;  // FE_SKYLINE (PresetRide 0x30220)
};

}  // namespace nfsu::frontend
