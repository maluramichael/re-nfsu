#pragma once
// Karriere von nfsu.exe mit Spielstand. Alles liegt neben der Exe, nie im Ordner des Originals (Application Data,
// "NFS Underground"), damit ein echtes NFSU-Profil nie überschrieben wird.
// Beim normalen Spielen gibt es Spielerprofile (Ordner nfsu-profiles, game/profiles.h); ein Spielstand aus der Zeit
// davor (nfsu-career.txt) geht an das erste Profil, die Datei bleibt liegen. -profiles <ordner> nimmt einen anderen
// Ordner.
// Ohne Profile laufen die Testschalter wie bisher: -career <datei> liest und schreibt genau diese Datei, -keys ohne
// beides nimmt nfsu-career.txt, und im Hintergrundmodus ohne -career wird nichts gelesen und nichts geschrieben
// (core/background.h), Testläufe ändern so nie die Karriere des Spielers.
#include <memory>
#include <string>
#include <vector>

#include "assets/car_presets.h"
#include "game/career.h"
#include "game/career_run.h"
#include "game/profiles.h"

namespace nfsu::app {

struct Options;
struct Context;

struct CareerStore {
    std::unique_ptr<Career> career;
    std::vector<CarPreset> presets;      // Autos der Gegner (FrontB 0x30220)
    std::string path;                    // Spielstand ohne Profile, leer: nicht speichern
    std::unique_ptr<Profiles> profiles;  // nullptr: ohne Profile
    std::unique_ptr<CareerRun> run;      // laufendes Event, überlebt die Moduswechsel zwischen den Etappen

    // Events aus FrontEnd/FrontB.lzc, Spielstand aus der Datei (falls vorhanden und gültig). nullptr ohne Daten.
    static std::unique_ptr<CareerStore> open(const Options& opt);
    void save() const;
    // Fahrername in Ergebnissen: das geladene Profil, sonst "Player".
    std::string player_name() const;
};

// The settings of the OPTIONS menu after a change: into the player's profile, without one into nfsu.ini. false: no
// profile is loaded.
bool save_options_to_profile(const Context& ctx);
void save_options(const Context& ctx);

}  // namespace nfsu::app
