#pragma once
// What the menu asks the app for: a race, a sound, a movie.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "frontend/track_table.h"
#include "game/car_customization.h"
#include "game/quick_race.h"

namespace nfsu::frontend {

// Wunsch des Menüs nach außen: dieses Rennen starten (entspricht QuickRace::StartRaceByMode 0x4b5c00
// mit [0x777cc8] = Modus und Einstellungssatz +8 = Strecke, +0xc = rückwärts; Caliko06 frontend_menu.md).
// Split screen: the car of the second player.
struct SecondCar {
    std::string car;
    std::array<int, 11> levels{};
    CarPartChoices parts{};  // NOLINT(readability-redundant-member-init)
};

struct RaceRequest {
    RaceMode mode = RaceMode::Circuit;
    int track_id = 0;
    bool reverse = false;
    std::string car;                     // CarTypeInfo-Name, leer = Vorgabe
    std::array<int, 11> levels{};        // Leistungsstufe 0..3 je Pfad (UpgradeSpec::level)
    CarPartChoices parts;                // Optik des Autos aus CUSTOMIZE RIDE
    QuickRaceOptions options;            // laps, skill, traffic and catch-up of the options screen
    std::vector<QuickRaceStage> series;  // several tracks in a row, else empty; track_id is the first
    std::optional<SecondCar> second{};   // split screen; NOLINT(readability-redundant-member-init)
};

// Ton, den das Menü verlangt (FE_SOUND_MENU_*, FE_SOUND_SUMMON_DIALOG); die App spielt ihn (audio::MenuSound).
enum class UiSound { Up, Down, Left, Right, Select, Back, Dialog, Refused };

// Movie the menu wants to play; the app plays it and comes back to the career, garage: into the garage. The flow itself
// goes on at once, so without an app (or without the file) nothing is missing.
struct MenuMovie {
    std::string name;
    bool garage = false;
    uint32_t briefing = 0;  // back into the briefing of this event
    bool tutorial = false;  // explainer of drag or drift: back into the quick race mode list
};

}  // namespace nfsu::frontend
