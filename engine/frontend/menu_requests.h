#pragma once
// What the menu asks the app for: a race, a sound, a movie.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/menu_sound.h"
#include "frontend/track_table.h"
#include "game/car_customization.h"
#include "game/quick_race.h"
#include "physics/car_info.h"

namespace nfsu::frontend {

// Wunsch des Menüs nach außen: dieses Rennen starten (entspricht QuickRace::StartRaceByMode 0x4b5c00
// mit [0x777cc8] = Modus und Einstellungssatz +8 = Strecke, +0xc = rückwärts; Caliko06 frontend_menu.md).
// Split screen: the car of the second player.
struct SecondCar {
    std::string car;
    UpgradeSpec upgrades{};  // NOLINT(readability-redundant-member-init)
    CarPartChoices parts{};  // NOLINT(readability-redundant-member-init)
    int turbo_brand = 0;     // Career::turbo_brand, for its sound
};

struct RaceRequest {
    RaceMode mode = RaceMode::Circuit;
    int track_id = 0;
    bool reverse = false;
    std::string car;                     // CarTypeInfo-Name, leer = Vorgabe
    UpgradeSpec upgrades;                // performance parts of the car
    CarPartChoices parts;                // its look
    int turbo_brand = 0;                 // Career::turbo_brand, for its sound
    QuickRaceOptions options;            // laps, skill, traffic and catch-up of the options screen
    std::vector<QuickRaceStage> series;  // several tracks in a row, else empty; track_id is the first
    std::optional<SecondCar> second{};   // split screen; NOLINT(readability-redundant-member-init)
};

// Question with OK and Cancel (GenericDialog.fng), focus on Cancel.
enum class Question {
    None,
    DeleteProfile,
    LogOut,
    Quit,
    Garage,
    Reward,
    LoadSave,
    Series,
    PerformancePart,
    Options,
    DriverProfile,
};

// Sound the menu asks for (FE_SOUND_MENU_*, FE_SOUND_SUMMON_DIALOG); the app plays it.
using UiSound = MenuSound;

// Movie the menu wants to play; the app plays it and comes back to the career, garage: into the garage. The flow itself
// goes on at once, so without an app (or without the file) nothing is missing.
struct MenuMovie {
    std::string name;
    bool garage = false;
    uint32_t briefing = 0;  // back into the briefing of this event
    bool tutorial = false;  // explainer of drag or drift: back into the quick race mode list
    bool splash = false;    // title film: back to the title page
};

}  // namespace nfsu::frontend
