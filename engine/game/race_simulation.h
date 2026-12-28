#pragma once
// Ein Rennen ohne Grafik: Streckendaten, Kollision, Fahrphysik aller Autos, KI-Fahrer und Rennablauf.
// nfsu.exe (app/race_mode) zeichnet es und gibt die Spielereingabe hinein; nfsu_test fährt es headless.
//
// Verbindet die Pakete:
//   assets/track_data (Route, Zonen, Marker), physics/track_collision (GroundSource, Wände),
//   physics/vehicle (PhysicsMover 0x4774a0), game/race (RaceManager), game/ai_driver.
// Rules of the integration that are our own (not from Speed.exe), marked in the code: pushing cars out of walls
// after each step, holding them with the handbrake in the countdown, resetting stuck AI cars (standing, no progress on
// the route), resetting after a free fall through the world, the sight test of the AI, its lane from the grid slot, one
// drivable line for all AI cars from the collision data and resetting the AI to its own line.
// From Speed.exe: the rubber band of the AI (game/rubber_band.h, 0x44bd10), the impulse car against car
// (Vehicle::collide) and the traffic (game/traffic.h).
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "assets/track_data.h"
#include "game/ai_driver.h"
#include "game/drag_race.h"
#include "game/drift_scoring.h"
#include "game/lap_time_table.h"
#include "game/over_car.h"
#include "game/quick_race.h"
#include "game/race.h"
#include "game/racing_line.h"
#include "game/remote_car.h"
#include "game/rubber_band.h"
#include "game/street_props.h"
#include "game/style_points.h"
#include "game/traffic.h"
#include "physics/car_info.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

namespace nfsu {

struct RaceSetup {
    int track_id = 1001;
    int laps = 2;
    bool reverse = false;
    std::string player_car = "RX7";
    std::vector<std::string> opponent_cars;  // je Eintrag ein KI-Gegner
    // Split screen (game type 4 in [0x777b3c]): the car of the second human, empty = one player. Two players race
    // alone, without AI opponents (0x4b4c6b sets [0x78a314] = 0); no knockout and no free run (the mode screen leaves
    // them out, 0x4b783f and 0x4b793f).
    std::string second_car{};                      // NOLINT(readability-redundant-member-init)
    std::optional<UpgradeSpec> second_upgrades{};  // unset: as player 1. NOLINT(readability-redundant-member-init)
    bool autodrive = false;                        // Spielerauto fährt die KI
    // Entwicklerschalter Über-Auto (-overcar) nur für das Spielerauto (Vehicle::set_boost).
    OverCar over_car;
    // Können der KI 0..9 (Schnellrennen mittel: 3..5 nach 0x77a428, vermutet die Mitte) und Gummiband an
    // ([0x78a400], Optionsbyte des Schnellrennens +0x1f).
    int ai_skill = 4;
    // Karriere: Können je Gegner (EventDesc Gegnerzeile +0x10 je Schwierigkeit), sonst ai_skill.
    std::vector<int> opponent_skills;
    // Career: fixed car rating per opponent (EventDesc opponent row +0x16), -1 tunes to the player's rating
    // (physics/ride_rating.h). Without an entry -1, as in every race outside the career (0x4b4380).
    std::vector<int> opponent_ratings;
    std::vector<int> opponent_aggression;  // career: class 0..2 per opponent (+0x18), without an entry 1 (0x4b42b6)
    // Quick race from the menu: opponents without a skill of their own roll one by the difficulty (0x4b42a1).
    bool roll_skills = false;
    float rubber_strength = 1.0f;  // S des Gummibands ([0x78a404] = EventDesc +0x12c, Schnellrennen 1.0)
    float drift_factor = 1.0f;     // Punktefaktor der Drift-Gegner ([0x78a380] = EventDesc +0x13c[Schwierigkeit])
    // Level 0..3 of all paths of the player's car (BuildCarPhysicsInfo 0x575960).
    int tune = 0;
    // Levels per path from the garage, replace tune when set.
    std::optional<UpgradeSpec> upgrades;
    bool catch_up = true;
    bool knockout = false;  // Lap Knock Out (RaceConfig::knockout)
    // Free run of the quick race (0x4b5090): alone on the track without an end (RaceConfig::free_run), opponent_cars is
    // ignored. The traffic follows the rules of street races (TrafficSetup::street_rules).
    bool free_run = false;
    // Zeitfahrt: Mit autodrive fährt der Prüffahrer (game/racing_line.h) statt der Routen-KI.
    bool time_trial = false;
    DriveMode mode = DriveMode::Street;  // Fahrphysik der Rennart (Drag, Drift)
    bool stability_control = true;       // option of the player, only for the player's car
    int difficulty = 1;                  // [0x78a3fc] 0..2, Schnellrennen Optionen +0x14
    bool career = false;                 // Karriere-Event (Drag: Faktoren und Startplatz, game/drag_race)
    uint32_t seed = 1;                   // Drag: Tausch der Startplätze; Zufall des Verkehrs
    // Verkehrsstufe 0..3 des Rennens ([0x78a2f0], game/traffic.h race_traffic_level). Das Gummiband wählt seine Kurve
    // danach (0x44c0e0). traffic_cars = false (nfsu.ini traffic = off) lässt nur die Autos weg.
    int traffic_level = 0;
    bool traffic_cars = true;
    StreetPropsMode street_props = StreetPropsMode::Original;  // nfsu.ini street_props
    // Race between games (engine/netrace): the other players take the place of opponent_cars and nobody else drives.
    std::vector<RemoteEntry> remotes;
    int start = 0;         // as RemoteEntry::start, for the player of this game
    float time_limit = 0;  // Zeitfahrt: Limit in s (EventDesc +0x1c), für den Zeitbonus der Style-Punkte
};

// What the options screen says (0x4b49e0 to 0x4b59b0). Laps count in circuit and drift, the other modes and the stages
// of a series have their own.
void apply_quick_race_options(const QuickRaceOptions& options, bool own_laps, RaceSetup& setup);

struct SimRacer {
    std::string car;
    std::string name;                   // of a player in another game, else empty
    std::unique_ptr<RemoteCar> remote;  // driven in another game
    std::unique_ptr<Vehicle> vehicle;
    std::unique_ptr<AiDriver> ai;       // Gegner; beim Spieler nur mit autodrive
    std::unique_ptr<LineDriver> pilot;  // statt ai: Prüffahrer in Zeitfahrten mit autodrive
    float stuck_for = 0;                // Sekunden ohne kStuckDistance Fortschritt (nur KI)
    int skill = 4;                      // 0..9 (KI-Fahrer vtable+0x58)
    UpgradeSpec upgrades;               // levels the car drives with
    Vec3 anchor;                        // Ort, an dem diese Zeit begann
    VehicleControls last_controls;      // Eingaben des letzten Physikschritts (Bremslicht, Effekte)
    float rubber_timer = 0;             // Zeit seit der letzten Gummiband-Rechnung (ctx+0x420)
    float nitro_wait = 0;               // Zeit seit dem letzten Nitroschuss der KI
    float best_progress = 0;            // bester Fortschritt (Runde + Anteil) für die Fortschrittsregel
    float no_progress_for = 0;          // Sekunden ohne kNoProgressDistance Gewinn
    float knocked_for = 0;              // Sekunden seit dem Ausscheiden (Lap Knock Out, nur Gegner)
    Vec3 last_reset;                    // Stelle der letzten Rücksetzung
    int same_reset = 0;                 // so oft hintereinander an derselben Stelle (nur mit Verkehr gezählt)
};

class RaceSimulation {
public:
    static constexpr float kStep = 1.0f / 60.0f;  // fester Physikschritt (Vehicle teilt intern weiter)
    // Eigene Regel: Steht ein Auto im laufenden Rennen so lange, wird es auf die Route zurückgesetzt.
    static constexpr float kStuckReset = 8.0f;
    static constexpr float kStuckDistance = 10.0f;
    // Eigene Regeln: Fortschritt auf der Route und freier Fall (siehe update).
    static constexpr float kNoProgressTime = 15.0f;
    static constexpr float kNoProgressDistance = 20.0f;
    static constexpr float kFallSpeed = 25.0f;
    static constexpr float kLandingHeight = 10.0f;  // m above the road: a fast fall this close is a jump that lands
    // Ein ausgeschiedener Gegner blinkt so lange und verschwindet dann (0x4350d0: car+0x888 = 2.0 aus 0x6b7b58,
    // car+0x8a8 = 1; 0x570b90 lässt das Zeichnen danach aus).
    static constexpr float kKnockoutFade = 2.0f;

    // Lädt Global/GLOBALB.BUN (Streckenliste, CarTypeInfo) und Tracks/TRACKB<id>.lzc. Wirft bei fehlenden Daten.
    RaceSimulation(const std::string& data_dir, const RaceSetup& setup);
    RaceSimulation(const RaceSimulation&) = delete;
    RaceSimulation& operator=(const RaceSimulation&) = delete;

    // Humans are the first racers: 1, or 2 in split screen.
    static constexpr size_t kMaxHumans = 2;
    size_t humans() const { return humans_; }
    // Spielereingabe für die nächsten Schritte (ein Schaltwunsch gilt einmal).
    void set_player_controls(const VehicleControls& c, size_t player = 0);
    // Ein Bild: feste Physikschritte, dann Rennablauf und Ereignisse (Zurücksetzen wird hier ausgeführt).
    // dt ist schon mit time_scale verlangsamt; der Schritt schrumpft mit, damit sich auch in der Zeitlupe
    // in jedem Bild etwas bewegt. Speed.exe gibt der Welt je Bild Bildzeit mal Faktor (0x420110, 0x420b40;
    // Caliko06 census/ghidra/decomp_0x401000_0x4a6800.c, Teilschritte dt/n: docs/re/physics.md).
    void update(float dt, double time_scale = 1.0);
    // Ereignisse seit dem letzten Aufruf (nach der Ausführung, zum Anzeigen und Protokollieren).
    std::vector<RaceEvent> take_events();
    void request_player_reset(size_t player = 0);

    // Race between games (race_simulation_remote.cpp): what this game tells the others about its car, and what comes
    // in about theirs. age: seconds since it was sent.
    [[nodiscard]] RemoteState own_state() const;
    void set_remote_state(size_t racer, const RemoteState& state, float age);
    void set_outcome(size_t racer, const RaceOutcome& outcome) { race_->set_outcome(racer, outcome); }
    void set_remote_points(size_t racer, float points);  // drift
    void set_remote_shifts(size_t racer, const DragShifts& shifts);
    bool between_games() const { return race_->config().between_games; }

    const Race& race() const { return *race_; }
    const TrackInfo& track_info() const { return info_; }
    const TrackData& track() const { return track_; }
    const TrackCollision& collision() const { return *collision_; }
    // Own rule: the car falls faster than kFallSpeed and no road is near below it, so it fell through the world.
    // Without the look at the road a jump was put back to a standstill just before it landed (1206 above 240 km/h).
    bool fell_out(const Vehicle& car) const;
    size_t racer_count() const { return racers_.size(); }
    const SimRacer& racer(size_t i) const { return racers_.at(i); }
    // Pause menu: the player's option in the running race.
    void set_stability_control(bool on) {
        for (size_t p = 0; p < humans_; ++p) racers_.at(p).vehicle->set_stability_control(on);
    }
    VehicleState state_of(size_t i) const;
    // false: ausgeschiedener Gegner, in diesem Bild nicht zeichnen (blinkt, danach weg).
    bool car_visible(size_t i) const;
    int wall_contacts() const { return wall_contacts_; }
    int car_contacts() const { return car_contacts_; }
    // Größter Stoß eines Autos gegen den Spieler (Teilnehmer 0) seit dem letzten Abruf, für die Crashkamera.
    // Verkehr (game/traffic.h), nullptr ohne. Er zählt weder für das Rennen noch für die Wertung.
    const Traffic* traffic() const { return traffic_.get(); }
    int traffic_contacts() const { return traffic_contacts_; }
    const StreetProps& street_props() const { return *props_; }
    // Drift-Wertung, nur im Driftrennen (sonst nullptr). Each human has their own.
    const DriftScoring* drift(size_t player = 0) const { return drift_.at(player).get(); }
    double drift_clock() const { return clock_; }  // Uhr der Wertung, für Probefahrten mit einer Kopie
    // Verkehr als Hindernisse auf der Route, Stand des letzten Physikschritts (auch für den Autopiloten).
    const std::vector<RoadObstacle>& obstacles() const { return obstacles_; }
    // Dragrennen (game/drag_race), sonst nullptr.
    const DragRace* drag() const { return drag_.get(); }
    // Style-Punkte des Spielers (game/style_points). Abgeschlossen im ersten Physikschritt nach seinem Ziel.
    const StylePoints& style() const { return *style_; }
    StyleMode style_mode() const { return style_mode_; }
    // Seconds along the racing line of the player's performance class, for the gaps of the race display.
    const LapTimeTable& lap_time_table() const { return lap_times_; }
    const RoadNetwork& roads() const { return roads_; }
    // Limit of a time trial in s (0x78a310), 0 in every other race.
    double time_limit() const { return double(time_limit_); }
    // Strecke des Spielers im laufenden Rennen in m (Statistik "Total Mileage").
    float player_meters() const { return player_meters_; }
    std::vector<StyleNotice> take_style_notices() { return style_->take_notices(); }
    // Text of the drift milestone reached since the last call, 0 = none.
    uint32_t take_drift_milestone() { return style_->take_milestone(); }
    float take_player_impact(size_t player = 0) { return std::exchange(player_impact_.at(player), 0.0f); }
    // Contacts of all cars since the last call, for the sparks (0x465830).
    std::vector<BodyContact> take_body_contacts() { return std::exchange(body_contacts_, {}); }
    // Drag: hits on a racer's body since the last call, for the damage one sees. Empty in every other race.
    std::vector<BodyHit> take_hits(size_t i) {
        return i < hits_.size() ? std::exchange(hits_[i], {}) : std::vector<BodyHit>();
    }
    // Wandberührung des Spielers seit dem letzten Abruf (für den Ton): ob berührt, und der größte Stoß.
    struct WallHit {
        bool touched = false;
        float impact = 0;
    };
    WallHit take_player_wall() {
        const WallHit hit = player_wall_;
        player_wall_ = {};
        return hit;
    }

private:
    void physics_step(bool running);
    void update_slipstream();
    void update_rivals();
    float resolve_walls(Vehicle& v);  // größter Wandstoß
    void collect_body_contacts();
    void collect_hits();
    void update_drift(size_t player);
    // Catch up between the two players of a split screen race (0x429b10).
    void update_catch_up();
    void handle_events();
    bool out_of_race(size_t i) const {  // ausgeschiedener Gegner
        return i != 0 && (race_->racer(i).knocked_out || race_->racer(i).retired == kDisconnected);
    }
    bool can_crash(size_t i) const { return !race_->racer(i).finished && !racers_[i].remote; }
    static std::vector<StartPose> grid_between_games(const std::vector<StartPose>& marks,
                                                     const RaceSetup& setup);  // by racer
    bool human(size_t i) const { return i < humans_; }                         // at this screen

    TrackInfo info_;
    TrackData track_;
    std::unique_ptr<TrackCollision> collision_;  // vor den Autos: Vehicle hält eine Referenz
    std::vector<CarInfo> car_infos_;
    std::unique_ptr<Race> race_;    // vor racers_: AiDriver halten race_->route()
    std::vector<SimRacer> racers_;  // [0] = Spieler
    std::array<VehicleControls, kMaxHumans> player_controls_{};
    size_t humans_ = 1;
    std::vector<SphereContact> contacts_;
    std::vector<BodyContact> body_contacts_;
    std::vector<std::vector<BodyHit>> hits_;  // by racer
    std::vector<RaceEvent> events_;
    float accumulator_ = 0;
    double step_ = kStep;  // Schritt dieses Bildes, in der Zeitlupe kürzer
    int wall_contacts_ = 0;
    int car_contacts_ = 0;
    std::array<float, kMaxHumans> player_impact_{};
    WallHit player_wall_;
    std::array<float, kMaxHumans> step_impact_{};  // Stoß des Spielers im laufenden Schritt (Drift-Wertung)
    std::array<bool, kMaxHumans> step_wall_{};
    double clock_ = 1;  // Uhr der Drift-Wertung in s
    // Style-Punkte (race_simulation_style.cpp)
    void setup_style(const ChunkFile& globalb, const RaceSetup& setup);
    void update_style();
    RoadNetwork roads_;
    LapTimeTable lap_times_;
    std::unique_ptr<StylePoints> style_;
    StyleMode style_mode_ = StyleMode::Circuit;
    float time_limit_ = 0;
    int style_direction_ = 0;
    float ride_height_ = 0;
    float step_car_hit_ = 0;  // Stoß des Spielers gegen ein Auto im laufenden Schritt, davon Verkehr
    float step_traffic_hit_ = 0;
    float player_meters_ = 0;
    bool step_purge_ = false;  // Nitrotaste vor dem Start
    std::array<std::unique_ptr<DriftScoring>, kMaxHumans> drift_;
    std::unique_ptr<DragRace> drag_;
    std::unique_ptr<Traffic> traffic_;         // nach race_ und collision_: hält Referenzen darauf
    std::vector<RoadRacer> rivals_;            // one entry per racer, for the opponents' Block action
    std::vector<RoadObstacle> obstacles_;      // der Verkehr, wie ihn die Gegner sehen
    std::vector<ObstacleForecast> forecasts_;  // drag races: the same with the next seconds
    int traffic_contacts_ = 0;
    int traffic_level_ = 0;
    std::vector<TrafficRacer> racer_view() const;
    void step_traffic(bool running);
    std::unique_ptr<StreetProps> props_;  // after collision_: holds a reference
    void step_props();                    // race_simulation_props.cpp
    // Rücksetzung eines hängenden Autos auf den Routenknoten bei ahead Metern voraus.
    bool reset_ahead(size_t i, VehicleState state, float ahead);
    // Zurücksetzen: KI-Autos auf ihre Linie bei ahead Metern voraus, sonst auf den Routenknoten (0x4314a0).
    bool reset_racer(size_t i, const VehicleState& state, float ahead);
    // Gemeinsame fahrbare Linie der KI (game/racing_line.h), jedes KI-Auto fährt parallel dazu.
    void build_ai_line(const std::vector<StartPose>& grid);
    RacerAiTuning ai_tuning_;
    float rubber_strength_ = 1.0f;
    bool catch_up_ = true;
    void update_rubber_band(size_t i);
};

}  // namespace nfsu
