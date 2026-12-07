#pragma once
// Karriere von nfsu.exe mit Spielstand. Die Datei liegt neben der Exe (nfsu-career.txt), nie im Ordner des
// Originals (Application Data, "NFS Underground"), damit ein echtes NFSU-Profil nie überschrieben wird.
// -career <datei> nimmt eine andere Datei (Szenarien, Tests). Im Hintergrundmodus ohne -career wird nichts gelesen
// und nichts geschrieben (core/background.h), Testläufe ändern so nie die Karriere des Spielers.
#include <memory>
#include <string>
#include <vector>

#include "assets/car_presets.h"
#include "career_direct.h"
#include "game/career.h"
#include "game/career_run.h"

namespace nfsu::app {

struct Options;

struct CareerStore {
    std::unique_ptr<Career> career;
    std::vector<CarPreset> presets;  // Autos der Gegner (FrontB 0x30220)
    std::string path;                // leer: nicht speichern
    std::unique_ptr<CareerRun> run;  // laufendes Event, überlebt die Moduswechsel zwischen den Etappen
    DirectRun direct;                // -event-id, -autocareer

    // Events aus FrontEnd/FrontB.lzc, Spielstand aus der Datei (falls vorhanden und gültig). nullptr ohne Daten.
    static std::unique_ptr<CareerStore> open(const Options& opt);
    void save() const;
};

}  // namespace nfsu::app
