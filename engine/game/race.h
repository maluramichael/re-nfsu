#pragma once
// Rennablauf: Startaufstellung, Countdown, Runden, Zwischenzeiten, Platzierung, Falschfahrt, Zurücksetzen.
//
// Vorbild: RaceManager in Speed.exe (Caliko06 docs/re/race_setup.md "Boundaries", "Defaults", "Lap / finish").
// Die Abläufe sind aus dem Dekompilat nachgebaut, die Adressen stehen an den jeweiligen Stellen in race.cpp:
//   0x422580 Startaufstellung, 0x434270/0x434810/0x434640 Grenzen, 0x434d10 Countdown,
//   0x433650 Überfahrt, 0x4338c0 Runden und Fortschritt, 0x434ed0 Platzierung,
//   0x430e00 Falschfahrt, 0x427ed0 Rücksetzzonen, 0x4314a0 Zurücksetzen auf die Route,
//   0x435570 Lap Knock Out, 0x4350d0 Ziel und Ausscheiden, 0x435bd0 kleinster freier Platz.
// Das Modul kennt kein Fahrzeug: Der Integrator meldet je Bild VehicleState und setzt Autos bei
// RaceEvent::Reset selbst um.
#include <string>
#include <vector>

#include "assets/track_data.h"
#include "game/road_reset.h"
#include "game/route.h"
#include "game/vehicle_state.h"
#include "physics/ground.h"

namespace nfsu {

struct RaceConfig {
    int laps = 2;                 // Rundenziel (0x78a31c); offene Strecken fahren immer 1 (0x434270)
    bool reverse = false;         // Rückwärts (0x78a2fc)
    bool open = false;            // Offene Route, Sprint (TrackInfo +0x69 -> 0x78a318)
    int finish_ordinal = 0;       // Auswahl des Zielmarkers (0x78a340), 0 = erster
    float countdown_step = 0.9f;  // Sekunden je Countdown-Ziffer (0x6b79e0 = 0.9; 1.0 bei 0x78a368)
    // Rücksetzzonen (Typ 2/3) auswerten. Die Route schneidet an Kreuzungen Ecken solcher Zonen, die im Spiel
    // hinter Absperrungen liegen. Solange keine Kollision Autos aufhält, kann der Integrator sie abschalten.
    bool zone_resets = true;
    bool knockout = false;  // Lap Knock Out ([0x78a30c] = 3): je Runde scheidet der Letzte aus
    // Free run (0x4b5090): lap target 0, laps are counted but nobody ever finishes (0x434270, 0x435a17).
    bool free_run = false;
    // Race between games: racer 0 is the one of this game, the others come in with set_progress, and the host of the
    // game gives out the places (set_outcome). Until then racer 0 has the best place that is free.
    bool between_games = false;

    // Übernimmt open aus der Streckenliste.
    static RaceConfig for_track(const TrackInfo& info, int laps, bool reverse);
};

enum class RaceState {
    Grid,       // Teilnehmer werden eingetragen, nichts läuft
    Countdown,  // 3, 2, 1 (0x434d10)
    Running,    // nach GO
    Finished,   // alle Teilnehmer im Ziel
};

// Startplatz: Position (z vom Boden, wenn bekannt) und Kurswinkel atan2(y, x).
struct StartPose {
    Vec3 position;
    float heading = 0;
};

enum class RaceEventType {
    Countdown,  // value = 3, 2, 1
    Go,
    Checkpoint,    // value = neuer Checkpoint (Grenze + Runde * 5, 0x4338c0)
    LapCompleted,  // value = abgeschlossene Runde (1-basiert), time = Rundenzeit
    Finished,      // value = Platz, time = Gesamtzeit
    KnockedOut,    // value = Platz, time = Rennzeit beim Ausscheiden (Lap Knock Out)
    WrongWayOn,
    WrongWayOff,
    Reset,    // pose = neue Position und Richtung
    Retired,  // value = Grund (Drag: 6 Motorschaden, 7 Totalschaden)
};

struct RaceEvent {
    RaceEventType type;
    int racer = -1;
    int value = 0;
    double time = 0;
    StartPose pose;
};

// retired of a racer whose game is gone; the state of the original with the text "Disconnected" (0x49d5b0).
constexpr int kDisconnected = 10;

// How the race ended for one racer, as the host of a race between games says.
struct RaceOutcome {
    int place = 0;
    double time = 0;
    double best_lap = 0;
    bool knocked_out = false;
    int retired = 0;  // reason as in RacerStatus
};

// Stand eines Teilnehmers. Feldnamen nach dem Rekord 0x13c Byte (0x4333c0, 0x4338c0).
struct RacerStatus {
    std::string name;
    bool human = false;

    int lap = -1;              // +8: Zielüberfahrten minus eins (Rundkurs startet hinter der Linie bei -1)
    int max_lap = 0;           // +9: höchste erreichte Runde, zählt für das Ziel
    int checkpoint = -1;       // +4: Grenze + lap * 5
    int max_checkpoint = -1;   // +6
    float percent = 0;         // aktueller Fortschritt auf der Route in Prozent (car+0x810 * 100)
    float prev_percent = 0;    // +0x1c, Wert des letzten Bildes
    float progress = 0;        // +0x14/+0x20: Runde + Anteil seit der Ziellinie (0x434a10), für die Platzierung
    int position = 0;          // +0xa: Platz 1..n
    bool finished = false;     // Rennen für diesen Teilnehmer vorbei (Zustand +0x10 ungleich 0)
    bool knocked_out = false;  // Zustand +0x10 = 3: ausgeschieden, hat verloren
    bool lap_done = false;     // +0xd: in diesem Bild eine neue Runde abgeschlossen
    int finish_place = 0;      // +0xc
    double finish_time = 0;    // Sekunden seit GO
    int retired = 0;           // ausgeschieden mit diesem Grund; dann gilt finished, Platz von hinten

    double lap_start_time = 0;
    std::vector<double> lap_times;         // je abgeschlossener Runde
    double best_lap = 0;                   // 0 = noch keine
    std::vector<double> checkpoint_times;  // Rennzeit beim Erreichen von max_checkpoint 0, 1, 2, ...

    bool wrong_way = false;
    RouteSample sample;  // letzte Projektion auf die Route

    // Rundenzahl für die Anzeige "Runde x / n": 1 vor der ersten Zielüberfahrt, nie über das Ziel hinaus (target 0:
    // free run, no limit).
    int display_lap(int target) const;
};

class Race {
public:
    // ground darf nullptr sein; dann behalten Startplätze die Markerhöhe und Rücksetzungen die Autohöhe.
    Race(const TrackData& track, const RaceConfig& config, const GroundSource* ground = nullptr);
    // Nicht kopier- oder verschiebbar: AiDriver halten eine Referenz auf route().
    Race(const Race&) = delete;
    Race& operator=(const Race&) = delete;

    // The road network for resets; it has to outlive the race. Without one they go to the nodes of the route.
    void set_roads(const RoadNetwork* roads) { roads_ = roads; }

    const Route& route() const { return route_; }
    const RaceConfig& config() const { return config_; }
    int lap_target() const { return lap_target_; }  // 0 = free run, no end

    // Grenzen in Prozent der Route (0x540 im Rennen). start_index/finish_index zeigen hinein.
    const std::vector<float>& boundaries() const { return boundaries_; }
    int start_index() const { return start_index_; }
    int finish_index() const { return finish_index_; }

    // Startplätze für count Autos (Grid__GetStartPositions 0x422580).
    std::vector<StartPose> grid(int count) const;

    // Teilnehmer eintragen (nur im Zustand Grid). Rückgabe: Index für update() und racer().
    int add_racer(const std::string& name, bool human);
    size_t racer_count() const { return racers_.size(); }
    const RacerStatus& racer(size_t i) const { return racers_.at(i); }
    // Teilnehmerindizes nach Platz (Platz 1 zuerst).
    std::vector<int> standings() const;

    // Startet den Countdown. Die Autos sollten auf ihren Startplätzen stehen.
    void start();
    RaceState state() const { return state_; }
    // 3, 2, 1 während des Countdowns, sonst 0.
    int countdown_digit() const;
    // Sekunden seit GO (0 davor).
    double race_time() const { return race_time_; }

    // Ein Bild: states[i] gehört zu Teilnehmer i. Wirft bei falscher Anzahl.
    void update(float dt, const std::vector<VehicleState>& states);
    // Ereignisse seit dem letzten Aufruf.
    std::vector<RaceEvent> take_events();

    // Ausscheiden (Drag, 0x43577c..0x43584b): bekommt den letzten freien Platz. Ohne Wirkung nach dem Ziel.
    void retire(int racer, int reason);
    // Race between games: where the car of another game is, and how the race ended for one of them. The outcome may
    // come again with another place, when somebody was faster but his message slower.
    void set_progress(size_t racer, int lap, int max_lap, float progress);
    void set_outcome(size_t racer, const RaceOutcome& outcome);
    // Zurücksetzen auf die Route (Taste, KI verloren): erzeugt ein Reset-Ereignis mit der Pose.
    // false, wenn der letzte Reset dieses Teilnehmers weniger als 2 s her ist (dann kein Ereignis).
    bool request_reset(int racer, const VehicleState& state);
    // Dasselbe mit vorgegebener Pose: 0x4314a0 setzt ein Auto mit Pfad über 0x427f70 auf seinen Pfad (Caliko06
    // docs/re/reset_causes.md, "Which function the player's reset runs"). Die KI nimmt ihre eigene Linie.
    bool request_reset_to(int racer, const StartPose& pose);
    // Seconds until a reset zone or the reset key works again for this racer, 0 or less when it does.
    double reset_hold(size_t racer) const;
    // Player__ResetToRoute 0x4314a0: the node of the road on the level of the car, in the direction of the race.
    StartPose reset_pose(const RoutePlace& car) const;

private:
    int add_boundary(const char* marker, float default_percent, int ordinal);
    void setup_boundaries();
    void update_racer(int i, const VehicleState& s);
    void count_crossings(int i);
    void knock_out();                                                        // 0x4356dc..0x435756
    bool elsewhere(int i) const { return config_.between_games && i != 0; }  // driven in another game
    void finish_laps();                                                      // 0x435a17: Rundenziel erreicht
    void finish(int i, int place, RaceEventType type);
    bool test_wrong_way(int i, const VehicleState& s);
    const TrackZone* find_zone(int first_type, int last_type, float x, float y) const;
    StartPose reset_pose_on_route(const RoutePlace& car) const;  // 0x4314a0 without a road network
    bool in_reset_zone(Vec3 p) const;
    float road_height(Vec3 node) const;
    void rank();
    // Bodenhöhe unter (x, y), gefragt ab probe_z; ohne Bodenquelle oder Treffer: fallback.
    float ground_z(float x, float y, float probe_z, float fallback) const;
    void emit(RaceEventType type, int racer, int value = 0, double time = 0, StartPose pose = {});

    TrackData track_;  // eigene Kopie (Marker, Zonen), damit das Rennen nicht an fremder Lebensdauer hängt
    RaceConfig config_;
    const GroundSource* ground_;
    const RoadNetwork* roads_ = nullptr;
    Route route_;
    int lap_target_ = 1;

    std::vector<float> boundaries_;
    int start_index_ = 0;
    int finish_index_ = 0;

    std::vector<RacerStatus> racers_;
    std::vector<RouteCursor> cursors_;
    std::vector<double> last_reset_;  // clock_ beim letzten Reset je Teilnehmer
    std::vector<bool> has_sample_;
    RaceState state_ = RaceState::Grid;
    double clock_ = 0;      // Sekunden seit start()
    double race_time_ = 0;  // Sekunden seit GO
    int last_digit_ = 0;
    int retired_count_ = 0;
    std::vector<RaceEvent> events_;
};

}  // namespace nfsu
