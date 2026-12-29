#pragma once
// Simple AI driver: steers at a point ahead on its line and frees itself backwards when it is stuck. The player's car
// with -autodrive chooses its speed by the curvature ahead, an opponent by the original's rule (set_pace).
//
// An opponent also drives on the racing lines of the road network and steers like the original (follow_roads). The
// player's car with -autodrive and the autopilot keep a line and a steering of their own. An over-car with -autodrive
// (-overcar) takes pace, line and steering of the opponents (RaceSimulation::follow_racing_line). Among other racers an
// opponent chooses between the actions of the original (game/opponent_actions.h), and one of them is backing out. All
// other drivers back out by an own rule with single values of the original (Caliko06 docs/re/ai_stuck.md):
//   - backing out for 1.3 s, then not again for 6 s (ai_stuck.md: 0x462ae0, 0x462aa0)
// More than 20 m beside the line counts as lost (ai_stuck.md: 0x6b7690 = 20.0) and asks for a reset, an own rule for
// all. Interface: VehicleState in, DriveControls out (game/vehicle_state.h). No vehicle model.
#include <functional>
#include <optional>
#include <vector>

#include "assets/track_data.h"
#include "game/drive_direction.h"
#include "game/opponent_actions.h"
#include "game/opponent_pace.h"
#include "game/opponent_path.h"
#include "game/opponent_steering.h"
#include "game/racing_line.h"
#include "game/road_obstacle.h"
#include "game/route.h"
#include "game/vehicle_state.h"

namespace nfsu {

struct AiSettings {
    float lane_offset = 0;          // seitlicher Versatz zur Route (m, entlang lateral_axis), je Gegner verschieden
    float max_speed = 55.0f;        // m/s (rund 200 km/h)
    float lateral_accel = 9.0f;     // m/s², bestimmt die Kurvengeschwindigkeit v = sqrt(a / Krümmung)
    float brake_decel = 10.0f;      // m/s², wie früh vor Kurven gebremst wird
    float lookahead_min = 8.0f;     // m
    float lookahead_time = 0.55f;   // s, Vorausschau wächst mit der Geschwindigkeit
    float full_steer_angle = 0.5f;  // rad Kursfehler, bei dem voll eingelenkt wird
    float stuck_speed = 2.0f;       // m/s, darunter zählt die Festgefahren-Zeit (eigene Wahl, ai_stuck.md nennt 5.0)
    float stuck_time = 1.5f;        // s (eigene Wahl statt 0,4 s, ai_stuck.md belegt Fehlauslösungen)
    float recover_time = 1.3f;      // s rückwärts (0x462ae0)
    float recover_cooldown = 6.0f;  // s (0x462aa0)
    float lost_distance = 20.0f;    // m neben Route und eigener Linie -> wants_reset (0x6b7690)
    float lost_time = 1.0f;         // s so lange, bevor wants_reset gilt (eigene Wahl)
    // Ausweichen vor Hindernissen (Verkehr): eigene Maße in m.
    float half_width = 1.0f;
    float half_length = 2.3f;
    // Aggression class 0..2 of an opponent (entrant +0x736), -1: never blocks. See OpponentActions.
    int aggression = -1;
    float attention = 1.0f;  // chance to notice a car ahead (0x462740)
    uint32_t seed = 1;       // for that chance
};

class AiDriver {
public:
    // route muss den Fahrer überleben (üblich: Race::route()). track ist optional: mit ihm weicht die Linie
    // den Rücksetzzonen (Typ 2/3) aus, die die Route an Kreuzungen anschneidet; danach wird er nicht mehr gebraucht.
    explicit AiDriver(const Route& route, AiSettings settings = {}, const TrackData* track = nullptr);

    // Ein Bild. race_running = false hält das Auto an (Countdown) und zählt kein Festfahren.
    DriveControls update(const VehicleState& car, float dt, bool race_running);

    // Zum Anzeigen und Prüfen.
    Vec3 target_point() const { return target_; }
    float target_speed() const { return target_speed_; }
    bool recovering() const { return recover_left_ > 0 || unstucks(); }
    // Seit lost_time mehr als lost_distance neben Route und eigener Linie: der Integrator sollte
    // Race::request_reset aufrufen (das Rennen sperrt Wiederholungen 2 s lang).
    // Also when it lay on its side for 5 s (OpponentActions::wants_reset).
    bool wants_reset() const { return lost_ || (actions_ && actions_->wants_reset()); }
    // Nach einem Reset aufrufen, damit Cursor und Festgefahren-Zeit neu beginnen.
    void notify_reset();

    // Optional (Integration, eigene Regel): Sichtprüfung gegen Wände. Liefert visible(von, nach) false, sucht der
    // Fahrer einen frei sichtbaren Zielpunkt: erst kürzere Vorausschau, dann seitlich versetzt. Nötig, weil die
    // Route an Kreuzungen Hausecken schneidet und auf geteilten Straßen über den Mittelstreifen läuft
    // (docs/module-collision.md); die Spiel-KI fährt stattdessen auf dem Straßennetz 0x34121/22.
    using Visibility = std::function<bool(Vec3 from, Vec3 to)>;
    void set_visibility(Visibility visible) { visible_ = std::move(visible); }

    // Optional (Integration, eigene Regel): fahrbare Linie aus den Kollisionsdaten. corridor ist eine Linie für alle
    // Autos des Rennens (game/racing_line.h, build_racing_line): Boden in Anschlusshöhe, Abstand zu Wänden und
    // Rücksetzzonen, kein Sprung auf eine andere Ebene, keine Sackgasse. Dieser Fahrer fährt parallel dazu im Abstand,
    // den er am Startplatz (Strecke start_distance) hat, und rückt näher heran, wo dort kein Platz ist.
    // free_at(p, near_z, z) sagt, ob an p Boden nahe near_z (Höhe nach z) mit Platz für ein Auto ist.
    // Warum nicht die Route: Sie läuft an Kurven über den Gehweg, auf geteilten Straßen über den Mittelstreifen und
    // auf TRACKB1008 bis 80 m neben beiden Fahrbahnen (Karten 3508, 3514, 3522).
    using GroundAt = std::function<bool(Vec3 p, float near_z, float& z)>;
    void follow_line(const RacingLine& corridor, float start_distance, const GroundAt& free_at);
    bool has_line() const { return line_built_; }
    // Punkt der eigenen Linie bei dieser Strecke (mit Bodenhöhe) und Fahrtrichtung dort, für Rücksetzungen.
    void line_pose(float distance, Vec3& position, float& heading) const;

    // Optional (Integration, eigene Regel): Hindernisse auf der Route, vor jedem update aktuell (Verkehr). Der Fahrer
    // rückt seine Linie seitlich daneben; findet er keine freie, bremst er. drivable(p) sagt, ob an p (z = Höhe des
    // Autos) Straße ohne Wand ist. Ohne Hindernisse ändert sich am Fahren nichts.
    void set_obstacles(const std::vector<RoadObstacle>* obstacles, std::function<bool(Vec3)> drivable = {}) {
        obstacles_ = obstacles;
        drivable_ = std::move(drivable);
    }
    // Optional: the racers of the race, current before every update, self is the own entry. Together with follow_roads
    // the driver goes round, passes and blocks them and the traffic of set_obstacles (game/opponent_actions.h).
    void set_rivals(const std::vector<RoadRacer>* rivals, size_t self) {
        rivals_ = rivals;
        self_ = self;
    }
    // Optional: target speed and pedals of the original's opponents instead of the own corner limit.
    void set_pace(const OpponentPace& pace) { pace_.emplace(pace); }
    // Optional: racing line and steering of the original's opponents. Where the roads end the own line goes on.
    void follow_roads(OpponentPath path, int car_class) {
        path_.emplace(std::move(path));
        steering_.emplace(car_class);
        actions_.emplace(OpponentActions::Character{settings_.aggression, settings_.attention, settings_.seed});
    }
    // Raw value of the rubber band, only with set_pace.
    void set_pace_scale(float scale) {
        if (pace_) pace_->set_scale(scale);
    }
    // Drives by the actions of the original, and backs out by them.
    [[nodiscard]] bool acts() const { return actions_ && rivals_ && on_roads(); }
    [[nodiscard]] OpponentAction action() const { return actions_ ? actions_->action() : OpponentAction::Drive; }
    // m to the right of the racing line it follows. The closest road node is no measure: at a junction it is often one
    // of another road.
    [[nodiscard]] std::optional<float> beside_line(Vec3 position) const;
    [[nodiscard]] bool wants_nitrous() const { return wants_nitrous_; }  // a shot to pass someone
    float evade_offset() const { return evade_; }  // zusätzliche Querablage wegen eines Hindernisses

    const AiSettings& settings() const { return settings_; }

    // Seitliche Verschiebung der Linie bei dieser Strecke, um Rücksetzzonen zu meiden (0 ohne track).
    float avoid_offset(float distance) const;

private:
    float corner_speed(float distance, float speed) const;
    // Throttle and brake for target_speed_.
    void set_pedals(DriveControls& c, const VehicleState& car, float dt, bool race_running);
    [[nodiscard]] bool on_roads() const { return path_ && path_->valid(); }
    // Where the line of this driver lies on the route, without evading.
    float line_lateral(float distance) const;
    void update_lost(const RouteSample& here, float dt);
    void steer_on_roads(DriveControls& c, const VehicleState& car, const RouteSample& here, float dt);
    void steer_on_own_line(DriveControls& c, const VehicleState& car, const RouteSample& here);
    void press_pedals(DriveControls& c, const VehicleState& car, OpponentPace& pace, float dt);
    // Own rule for a driver without actions: backs out of a corner where the car is stuck.
    void back_out(DriveControls& c, float speed, float dt, bool race_running);
    void build_avoidance(const TrackData& track);
    Vec3 line_point(float distance) const;  // Punkt der eigenen Linie (eben)
    int entry(float distance) const;        // Eintrag der Ausweichtabelle zu dieser Strecke

    Vec3 visible_target(const VehicleState& car, float distance, float lateral, float lookahead) const;
    struct Obstruction {
        float gap = 1e9f;  // frei bis hierher
        float speed = 0;
        bool found = false;
    };
    // Erstes Hindernis, das bei der Lage extra im Weg wäre.
    Obstruction obstruction(const VehicleState& car, const RouteSample& here, float speed, float extra) const;
    // Straße ohne Wand auf der Lage extra bis reach m voraus.
    bool open_road(const VehicleState& car, const RouteSample& here, float extra, float reach) const;
    [[nodiscard]] bool unstucks() const { return action() == OpponentAction::GetUnstuck; }
    [[nodiscard]] OpponentBody own_body(const VehicleState& car, const OpponentPath& path, float speed) const;
    [[nodiscard]] static Facing facing(const VehicleState& car, const OpponentPath& path);
    [[nodiscard]] std::vector<Neighbour> neighbours(const RouteSample& here, float speed) const;
    void add_traffic(std::vector<Neighbour>& out, const RouteSample& here, float speed) const;
    // Way for this step from the actions, returns the speed limit.
    float act(const VehicleState& car, const RouteSample& here, float speed, float dt);
    // The same, without roads from evading.
    float choose_lane(const VehicleState& car, const RouteSample& here, float speed, float dt);
    // Neue Ausweichlage und Höchsttempo wegen der Hindernisse.
    float avoid_obstacles(const VehicleState& car, const RouteSample& here, float speed, float dt);

    std::optional<OpponentPace> pace_;
    std::optional<OpponentPath> path_;
    DriveDirection direction_;
    bool rolls_back_ = false;  // the steering is mirrored
    std::optional<OpponentSteering> steering_;
    std::optional<OpponentActions> actions_;
    const std::vector<RoadObstacle>* obstacles_ = nullptr;
    std::function<bool(Vec3)> drivable_;
    const std::vector<RoadRacer>* rivals_ = nullptr;
    size_t self_ = 0;
    bool wants_nitrous_ = false;
    std::optional<float> ordered_speed_;  // of an action, instead of the speed of the road
    double race_clock_ = 0;               // s since the start
    float evade_ = 0;                     // aktuelle Querablage
    float evade_goal_ = 0;                // gewählte Ausweichlage
    const Route& route_;
    AiSettings settings_;
    Visibility visible_;
    std::vector<float> avoid_;    // je 2 m Strecke
    std::vector<float> height_;   // Bodenhöhe der eigenen Linie je Eintrag (nur mit follow_line)
    std::vector<char> grounded_;  // 1: dort Boden und Platz für ein Auto (Ort zum Zurücksetzen)
    bool line_built_ = false;
    std::vector<TrackZone> zones_;  // Rücksetzzonen (Typ 2/3) dieser Fahrtrichtung, für follow_line
    RouteCursor cursor_;
    Vec3 target_;
    float target_speed_ = 0;
    float stuck_for_ = 0;
    float recover_left_ = 0;
    float cooldown_left_ = 0;
    float recover_steer_ = 0;
    bool lost_ = false;
    float lost_for_ = 0;
};

// Einfaches Fahrzeug nach dem Einspurmodell, ohne Reifen und Kollision. Für Tests der KI und des Rennablaufs
// und als Platzhalter, solange das Fahrzeugpaket fehlt. Lenkung wie DriveControls::steer (positiv = Kurswinkel wächst).
class KinematicCar {
public:
    struct Params {
        float wheelbase = 2.6f;        // m
        float max_wheel_angle = 0.6f;  // rad bei steer = 1
        float accel = 6.0f;            // m/s² bei Vollgas
        float brake = 12.0f;           // m/s² bei Vollbremsung
        float reverse_accel = 3.0f;    // m/s²
        float drag = 0.0012f;          // 1/m: Verzögerung = drag * v²
        float roll = 0.3f;             // m/s² Rollwiderstand
    };

    KinematicCar() = default;
    KinematicCar(Vec3 position, float heading, Params params);
    KinematicCar(Vec3 position, float heading) : KinematicCar(position, heading, Params{}) {}

    void step(const DriveControls& c, float dt);
    VehicleState state() const;
    void place(Vec3 position, float heading);  // Reset: steht danach

    float heading() const { return heading_; }
    float speed() const { return speed_; }  // vorzeichenbehaftet entlang der Fahrzeugachse

private:
    Params p_;
    Vec3 pos_;
    float heading_ = 0;
    float speed_ = 0;
};

}  // namespace nfsu
