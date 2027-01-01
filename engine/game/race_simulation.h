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
#include "game/mover_choice.h"
#include "game/plane.h"
#include "game/race.h"
#include "game/race_setup.h"
#include "game/racing_line.h"
#include "game/remote_car.h"
#include "game/rubber_band.h"
#include "game/street_props.h"
#include "game/style_points.h"
#include "game/touch_timer.h"
#include "game/traffic.h"
#include "game/train.h"
#include "physics/car_info.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

namespace nfsu {

struct SimRacer {
    std::string car;
    std::string name;                   // of a player in another game, else empty
    std::unique_ptr<RemoteCar> remote;  // driven in another game
    std::unique_ptr<Vehicle> vehicle;
    std::unique_ptr<AiDriver> ai;       // Gegner; beim Spieler nur mit autodrive
    std::unique_ptr<LineDriver> pilot;  // statt ai: Prüffahrer in Zeitfahrten mit autodrive
    MoverChoice mover;                  // which physics it drives with
    float stuck_for = 0;                // Sekunden ohne kStuckDistance Fortschritt (nur KI)
    int skill = 4;                      // 0..9 (KI-Fahrer vtable+0x58)
    UpgradeSpec upgrades;               // levels the car drives with
    Vec3 anchor;                        // Ort, an dem diese Zeit begann
    VehicleControls last_controls;      // Eingaben des letzten Physikschritts (Bremslicht, Effekte)
    std::unique_ptr<RoadPace> pace;     // speeds of the road for its car, only an opponent on the street
    float rubber_timer = 0;             // Zeit seit der letzten Gummiband-Rechnung (ctx+0x420)
    float nitro_wait = 0;               // Zeit seit dem letzten Nitroschuss der KI
    float best_progress = 0;            // bester Fortschritt (Runde + Anteil) für die Fortschrittsregel
    float no_progress_for = 0;          // Sekunden ohne kNoProgressDistance Gewinn
    TouchTimer front_touch, rear_touch;
    float knocked_for = 0;  // Sekunden seit dem Ausscheiden (Lap Knock Out, nur Gegner)
    Vec3 last_reset;        // Stelle der letzten Rücksetzung
    int same_reset = 0;     // so oft hintereinander an derselben Stelle (nur mit Verkehr gezählt)
};

class RaceSimulation {
public:
    static constexpr float kStep = 1.0f / 60.0f;  // fester Physikschritt (Vehicle teilt intern weiter)
    // Own rule: a computer's car that stands so long in the race is put back on the route (not the opponents of a
    // street race, docs/module-dynamics/opponents.md "Actions of the opponents").
    static constexpr float kStuckReset = 8.0f;
    static constexpr float kStuckDistance = 10.0f;
    // Own rules: progress on the route and free fall (see update).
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
    // Over the bits of the race time and of every car: two runs with the same hash drove the same race so far.
    uint32_t state_hash() const;
    // false: ausgeschiedener Gegner, in diesem Bild nicht zeichnen (blinkt, danach weg).
    bool car_visible(size_t i) const;
    int wall_contacts() const { return wall_contacts_; }
    int car_contacts() const { return car_contacts_; }
    // Größter Stoß eines Autos gegen den Spieler (Teilnehmer 0) seit dem letzten Abruf, für die Crashkamera.
    // Verkehr (game/traffic.h), nullptr ohne. Er zählt weder für das Rennen noch für die Wertung.
    const Traffic* traffic() const { return traffic_.get(); }
    // The train of a drag track (game/train.h), nullptr without.
    const Train* train() const { return train_ ? &*train_ : nullptr; }
    // The plane beside the road (game/plane.h), nullptr without.
    const Plane* plane() const { return plane_ ? &*plane_ : nullptr; }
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
    // The car of a racer without its parts.
    const CarInfo& stock_car(size_t i) const { return find_car_info(car_infos_, racers_[i].car); }
    // Limit of a time trial in s (0x78a310), 0 in every other race.
    double time_limit() const { return double(time_limit_); }
    // Strecke des Spielers im laufenden Rennen in m (Statistik "Total Mileage").
    float player_meters() const { return player_meters_; }
    std::vector<StyleNotice> take_style_notices() { return style_->take_notices(); }
    // Text of the drift milestone reached since the last call, 0 = none.
    uint32_t take_drift_milestone() { return style_->take_milestone(); }
    float take_player_impact(size_t player = 0) { return std::exchange(player_impact_.at(player), 0.0f); }
    // Contacts of all cars since the last call, for the sparks (0x465830).
    // Street props that were hit since the last call. Cars: the racers, then the traffic.
    std::vector<PropHit> take_prop_hits() { return std::exchange(prop_hits_, {}); }
    std::vector<BodyContact> take_body_contacts() { return std::exchange(body_contacts_, {}); }
    // Drag: hits on a racer's body since the last call, for the damage one sees. Empty in every other race.
    std::vector<BodyHit> take_hits(size_t i) {
        return i < hits_.size() ? std::exchange(hits_[i], {}) : std::vector<BodyHit>();
    }

private:
    // Parts of the constructor.
    struct RacerSeat;
    void load_car_hulls(const RaceSetup& setup, const std::string& data_dir);
    SimRacer make_racer(const RacerSeat& seat, const RaceSetup& setup, uint32_t& skill_seed);
    UpgradeSpec racer_upgrades(const RacerSeat& seat, const CarInfo& stock, const RaceSetup& setup) const;
    std::unique_ptr<Vehicle> make_vehicle(const RacerSeat& seat, const CarInfo& stock, const UpgradeSpec& spec,
                                          const RaceSetup& setup) const;
    std::unique_ptr<LineDriver> make_line_pilot(const StartPose& start, const Vehicle& vehicle,
                                                const RaceSetup& setup) const;
    std::unique_ptr<AiDriver> make_ai_driver(const RacerSeat& seat, int skill, const RaceSetup& setup);
    void start_traffic(const ChunkFile& globalb, const RaceSetup& setup, const StartPose& player_start);

    void physics_step(bool running);
    // Parts of physics_step.
    void step_racer(size_t i, bool running, float step);
    VehicleControls racer_controls(size_t i, bool running, float step);
    void add_ai_nitrous(SimRacer& r, VehicleControls& c, float step);
    void collide_cars(bool running);
    void car_contact(size_t i, size_t k, float j, bool running);
    void choose_mover(size_t i, bool running);
    void update_slipstream();
    void update_rivals();
    [[nodiscard]] bool backs_out(size_t i) const;  // an opponent out of a jam or an accident
    float resolve_walls(Vehicle& v);               // größter Wandstoß
    void collect_body_contacts();
    void collect_hits();
    void update_drift(size_t player);
    // Catch up between the two players of a split screen race (0x429b10).
    void update_catch_up();
    void handle_events();
    bool out_of_race(size_t i) const {  // ausgeschiedener Gegner
        return i != 0 && (race_->racer(i).knocked_out || race_->racer(i).retired == kDisconnected);
    }
    // A car with a blown engine rolls on and can still be totaled (0x465e28).
    bool can_crash(size_t i) const {
        const RacerStatus& r = race_->racer(i);
        return (!r.finished || r.retired == kDragBlownEngine) && !racers_[i].remote;
    }
    bool human(size_t i) const { return i < humans_; }  // at this screen

    TrackInfo info_;
    TrackData track_;
    std::unique_ptr<TrackCollision> collision_;  // vor den Autos: Vehicle hält eine Referenz
    std::vector<CarInfo> car_infos_;
    std::unique_ptr<Race> race_;    // vor racers_: AiDriver halten race_->route()
    std::vector<SimRacer> racers_;  // [0] = Spieler
    std::array<VehicleControls, kMaxHumans> player_controls_{};
    size_t humans_ = 1;
    std::vector<SphereContact> contacts_;
    static constexpr size_t kKeptContacts = 64;  // nobody takes them in a run without graphics
    std::vector<BodyContact> body_contacts_;
    std::vector<PropHit> prop_hits_;
    std::vector<std::vector<BodyHit>> hits_;  // by racer
    std::vector<RaceEvent> events_;
    float accumulator_ = 0;
    double step_ = kStep;  // Schritt dieses Bildes, in der Zeitlupe kürzer
    int wall_contacts_ = 0;
    int car_contacts_ = 0;
    std::array<float, kMaxHumans> player_impact_{};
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
    double time_limit_ = 0;
    int style_direction_ = 0;
    float ride_height_ = 0;
    float step_car_hit_ = 0;  // Stoß des Spielers gegen ein Auto im laufenden Schritt, davon Verkehr
    float step_traffic_hit_ = 0;
    float player_meters_ = 0;
    bool step_purge_ = false;  // Nitrotaste vor dem Start
    std::array<std::unique_ptr<DriftScoring>, kMaxHumans> drift_;
    std::unique_ptr<DragRace> drag_;
    std::unique_ptr<Traffic> traffic_;         // nach race_ und collision_: hält Referenzen darauf
    std::vector<RoadRacer> rivals_;            // one entry per racer, for the opponents' actions
    std::vector<RoadObstacle> obstacles_;      // der Verkehr, wie ihn die Gegner sehen
    std::vector<ObstacleForecast> forecasts_;  // drag races: the same with the next seconds
    int traffic_contacts_ = 0;
    int traffic_level_ = 0;
    std::vector<TrafficRacer> racer_view() const;
    void step_traffic(bool running);
    std::optional<Train> train_;  // race_simulation_train.cpp, after race_: holds a reference to the route
    void step_train(Train& train, bool running);
    std::optional<Plane> plane_;  // race_simulation_plane.cpp
    void step_plane(Plane& plane);
    std::unique_ptr<StreetProps> props_;  // after collision_: holds a reference
    void step_props();                    // race_simulation_props.cpp
    void watch_racer(size_t i, const VehicleState& state, bool running, float dt);
    // Puts a stuck car on the node of the route ahead meters ahead.
    bool reset_ahead(size_t i, VehicleState state, float ahead);
    // Puts AI cars back on their line ahead meters ahead, others on the node of the route (0x4314a0).
    bool reset_racer(size_t i, const VehicleState& state, float ahead);
    // Gemeinsame fahrbare Linie der KI (game/racing_line.h), jedes KI-Auto fährt parallel dazu.
    void build_ai_line(const std::vector<StartPose>& grid);
    void set_opponent_pace(uint32_t seed);
    void follow_racing_line(size_t k, int line, int skill, uint32_t seed);
    RacerAiTuning ai_tuning_;
    float rubber_strength_ = 1.0f;
    bool catch_up_ = true;
    void update_rubber_band(size_t i);
};

}  // namespace nfsu
