#pragma once

namespace nfsu::frontend {

// Bildschirme des Menüablaufs. Ug...: Karriere (MU_UG_UndergroundMenu, MU_UG_MapScreen, MU_UG_EventBriefing,
// CUSTOMIZE auf MU_PerformanceStats, siehe career_screens.h).
// Options...: Rubrikenwahl, Einstellungsliste und Tastenbelegung (options_screens.h).
enum class Screen {
    MainMenu,
    ModeSelect,
    TrackSelect,
    CarSelect,
    Tuning,       // performance levels outside the career (tuning_page.h)
    TuningBrand,  // brand of the part chosen in Tuning (brand_page.h)
    UgMenu,
    UgMap,
    UgBriefing,
    UgShop,
    UgBrand,         // brand of the performance part chosen in UgShop (brand_page.h)
    UgRank,          // Underground Rankings (rank_screen.h)
    UgStats,         // STATISTICS (stats_screen.h), vom Hauptmenü und vom Knotenpunkt
    UgExplained,     // Willkommenstext vor einer neuen Karriere (MU_UG_Explained)
    UgChooseCar,     // erstes Auto nach dem Prolog (MU_UG_ChooseCareerCar)
    UgMagazine,      // "Hot Off The Press": gewonnenes Magazin (MU_UG_MagazineGiveth)
    UgMagazineList,  // MAGAZINES im Knotenpunkt (magazine_screen.h)
    UgCover,         // Titelseite eines gewonnenen Magazins (DummyMagazine)
    Options,
    OptionsList,
    OptionsControls,
    OptionsTrax,               // EA GAMES TRAX (trax_screen.h)
    OptionsHud,                // DISPLAY, Setup Player HUD (hud_setup_screen.h)
    OptionsGraphics,           // Configure Graphics Card (PC_graphics.fng)
    OptionsGraphicsCustomize,  // Customize Display Settings (PC_customize_graphics.fng)
    RideSelect,                // CUSTOMIZE RIDE: Autowahl (MU_MainMenuCarCustomize)
    Garage,                    // Optik und Knoten der Garage (garage_screens.h)
    Profile,                   // USER PROFILE vor dem Hauptmenü (profile_screens.h)
    Credits,                   // OPTIONS, CREDITS (credits_screen.h)
    UgReward,                  // unique part from TJ or Samantha after a won event (reward_screens.h)
    LoadSave,                  // save games of the profile (load_save_screen.h)
    RaceOptions,               // options of the quick race (MU_QuickRaceOptions_PC)
    OnlineMenu,                // PLAY ONLINE (online_screens.h)
    OnlineModes,               // race to host
    OnlineGames,               // list of games to join
    OnlineRoom,                // the players wait for the host
    Splash,                    // the title page after the intro (splash_screen.h)
};

// Name für Logzeilen.
inline const char* screen_name(Screen s) {
    static const char* const kNames[] = {
        "MainMenu",        "ModeSelect",     "TrackSelect", "CarSelect",       "Tuning",
        "TuningBrand",     "UgMenu",         "UgMap",       "UgBriefing",      "UgShop",
        "UgBrand",         "UgRank",         "UgStats",     "UgExplained",     "UgChooseCar",
        "UgMagazine",      "UgMagazineList", "UgCover",     "Options",         "OptionsList",
        "OptionsControls", "OptionsTrax",    "OptionsHud",  "OptionsGraphics", "OptionsGraphicsCustomize",
        "RideSelect",      "Garage",         "Profile",     "Credits",         "UgReward",
        "LoadSave",        "RaceOptions",    "OnlineMenu",  "OnlineModes",     "OnlineGames",
        "OnlineRoom",      "Splash"};
    return kNames[static_cast<int>(s)];
}

inline bool is_career_screen(Screen s) {
    return s == Screen::UgMenu || s == Screen::UgMap || s == Screen::UgBriefing || s == Screen::UgShop ||
           s == Screen::UgBrand;
}

// The two pages of the performance shop.
inline bool is_performance_shop(Screen s) {
    return s == Screen::UgShop || s == Screen::UgBrand;
}

// The two pages of the performance parts outside the career.
inline bool is_tuning(Screen s) {
    return s == Screen::Tuning || s == Screen::TuningBrand;
}

inline bool is_online_screen(Screen s) {
    return s == Screen::OnlineMenu || s == Screen::OnlineModes || s == Screen::OnlineGames || s == Screen::OnlineRoom;
}

inline bool is_options_screen(Screen s) {
    return s == Screen::Options || s == Screen::OptionsList || s == Screen::OptionsControls ||
           s == Screen::OptionsTrax || s == Screen::OptionsHud || s == Screen::OptionsGraphics ||
           s == Screen::OptionsGraphicsCustomize;
}

}  // namespace nfsu::frontend
