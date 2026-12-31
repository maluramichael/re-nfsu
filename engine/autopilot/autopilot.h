#pragma once
// Der Autopilot (-autopilot, -showcase): spielt das Spiel vom Programmstart bis zum Abspann mit dem, was ein Spieler
// hat. Er sieht nur zu (Scene, alles const) und liefert je Bild Eingaben: eine Menütaste, ein getipptes Zeichen oder
// im Rennen den Stand eines Gamepads. Er setzt nirgends Zustand, startet keine Rennen und vergibt nichts. Die einzige
// Hilfe ist der Entwicklerschalter Über-Auto, den er mitzählt (docs/durchspielen.md).
// Ohne Grafik und ohne Fenster, die Programme verbinden ihn (app/autopilot_glue).
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "autopilot/menu_pilot.h"
#include "autopilot/race_pilot.h"
#include "frontend/front_end_flow.h"
#include "frontend/pause_menu.h"
#include "frontend/race_results.h"
#include "game/career.h"
#include "game/career_run.h"

namespace nfsu::autopilot {

// Was gerade zu sehen ist. Höchstens eines von movie, menu, race ist gesetzt.
struct Scene {
    bool movie = false;
    const frontend::FrontEndFlow* menu = nullptr;
    const RaceSimulation* race = nullptr;
    const frontend::PauseMenu* pause = nullptr;      // Rennen angehalten
    const frontend::ResultsFlow* results = nullptr;  // Seiten nach dem Rennen
    const Career* career = nullptr;
    const CareerRun* run = nullptr;  // laufendes Karriere-Event
    bool jump_camera = false;        // Sprungkamera im Bild, fürs Log
};

struct Input {
    std::optional<frontend::MenuKey> key;  // einmal drücken und loslassen
    bool escape = false;                   // Escape einmal drücken (Pause)
    char typed = 0;                        // ein Zeichen der Namenseingabe
};

struct Settings {
    std::string driver = "Autopilot";  // Profilname, höchstens 12 Buchstaben und Ziffern
    int difficulty = 1;                // Wahl im Briefing 0..2
    uint32_t play_to = 0;              // nach diesem Event aufhören (0 = bis zum Abspann)
    std::string helps;                 // genutzte Hilfen im Klartext, leer = keine
    int help_count = 0;
    // Zum Zuschauen (Videoaufnahme): Menütasten um diesen Faktor langsamer, Filme der Karriere ansehen. Die
    // Rennen fährt er gleich.
    float pace = 1;
    bool watch_films = false;
};

struct Tally {
    int events = 0;       // gefahrene Events
    int won = 0;          // davon gewonnen
    int lost = 0;         // verlorene Versuche (Etappe oder Event)
    int repeated = 0;     // Wiederholungen über Restart
    int stages = 0;       // gefahrene Etappen samt Wiederholungen
    int respots = 0;      // Taste "Zurücksetzen"
    int reloads = 0;      // Profil abgemeldet und neu geladen
    bool finale = false;  // Finale gewonnen und Glückwunsch gesehen
    bool credits = false;
};

class Autopilot {
public:
    explicit Autopilot(Settings settings);

    // Ein Bild mit dt Sekunden Spielzeit.
    Input update(const Scene& scene, float dt);
    // Gamepad im Rennen; die Rennsitzung liest es als weitere Eingabequelle.
    const ActionState& pad() const { return pad_; }
    // Der Spielmodus wurde neu aufgebaut (neues Rennen, Menü, Film).
    void mode_changed();

    // Fertig: Abspann gesehen, Teilstrecke erreicht oder aufgegeben.
    bool done() const { return done_; }
    bool failed() const { return !failure_.empty(); }
    const Tally& tally() const { return tally_; }
    // Zeile für die Einblendung ("Rennen 7/112, Hilfen: 0").
    std::string overlay() const;
    // Ergebniszeile für das Log.
    std::string summary() const;
    // Einmalig die Nummer eines Events, das gleich zum ersten Mal gefahren wird (Schnappschuss des Spielstands).
    uint32_t take_event_start();

private:
    void watch(const Scene& scene, float dt);
    void fail(const Scene& scene, const std::string& why);
    void finish_event(const Career& career);
    Input race(const Scene& scene, float dt);
    Input pause(const Scene& scene);
    // The button he wants in the menu after a race.
    PostRaceAction after_race(const Scene& scene) const;
    // The parts for the next try after enough lost races with this car. nullopt: as it is.
    std::optional<UpgradeSpec> weaker_car(const Scene& scene) const;
    Input results(const Scene& scene);

    Settings settings_;
    Tally tally_;
    MenuPilot menu_;
    std::unique_ptr<RacePilot> driver_;
    ActionState pad_;
    float wait_ = 0.5f;       // bis zur nächsten Taste
    bool menu_seen_ = false;  // Filme davor sind das Intro
    bool done_ = false;
    std::string failure_;

    uint32_t event_ = 0;  // laufendes Event, 0 = keins
    int attempt_ = 0;     // lost attempts at this race, the next one drives another way
    int retries_ = 0;     // the same for the whole event
    uint32_t event_start_ = 0;
    bool answered_ = false;   // the menu after the race, it stays in the picture for a moment
    bool to_garage_ = false;  // left a lost event to change the parts, it goes on after that
    bool stage_counted_ = false;
    bool restarting_ = false;  // über die Pause neu starten
    int total_events_ = 112;
    int next_number_ = 1;

    // Hänger
    std::string signature_;
    float unchanged_for_ = 0;
    float since_result_ = 0;
    float best_progress_ = -1;
    float stalled_race_ = 0;
};

}  // namespace nfsu::autopilot
