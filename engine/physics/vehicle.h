#pragma once
// Fahrphysik eines Autos, nachgebaut nach dem PhysicsMover von Speed.exe (0x4774a0 und alle Aufgerufenen).
//
// Aufbau wie im Original (Konstruktor 0x476840): ein starrer Körper (RigidBody, Impuls und Drehimpuls als
// Zustand), vier Räder (Wheel, Drehwinkel und Drehzahl als Zustand), vier Federbeine (Suspension), ein Motor
// (Engine, Drehzahl) und ein Antriebsstrang (DriveTrain, Kupplung). Je Bild teilt 0x4774a0 den Schritt in
// n = int(dt / 0.0044) + 1 Teilschritte. Jeder Teilschritt (PhysicsSystem::IntegrateStep 0x46aa40):
//   1. Ableitungen aller Bauteile in Listenreihenfolge (Körper, Rad 0, Feder 0, ..., Motor, Antriebsstrang),
//   2. ein Euler-Schritt auf alle Zustände,
//   3. Nachrechnen je Bauteil (0x46abd0: Körper 0x585810, Rad 0x586da0, Feder 0x588580, Motor 0x46ca90,
//      Antriebsstrang 0x46db60), Anschlagstöße 0x477300,
//   4. PostStep 0x4783c0: Radlast 0x586f10, Reifenkräfte 0x478570, Kräfte an den Körper für den nächsten Schritt.
// Wanken, Nicken und Einfedern entstehen daraus von selbst: die Reifenkräfte greifen am Aufstandspunkt an,
// die Federn tragen den Körper.
//
// Koordinaten: Welt Z oben. Fahrzeug x vorn, y links, z oben. Der Körper sitzt im Schwerpunkt, der laut
// phys+0x0 gegenüber dem Modellursprung versetzt ist; position() und world_matrix() geben den Modellursprung.
// Einheiten wie im Spiel: Masse t, Kraft kN, Moment kN*m, dann ist kN/t = m/s².
#include <array>
#include <cstdint>
#include <utility>
#include <vector>

#include "core/math.h"
#include "physics/body_contact.h"
#include "physics/car_info.h"
#include "physics/convex_hull.h"
#include "physics/drag_shift.h"
#include "physics/ground.h"
#include "physics/rigid_body.h"
#include "physics/road_contacts.h"
#include "physics/steering.h"
#include "physics/vehicle_motion.h"
#include "physics/vehicle_state.h"

namespace nfsu {

// SolveWheelContacts 0x478570 (z. B. 0x4787d3..0x478829): Bodenbeschleunigung am Rad entlang der Radlängsachse,
// so wie das Original sie bildet. Die Radmatrix wheel+0xb0 hat die Achsen als Zeilen (Längsachse +0xb0/+0xb4,
// Querachse +0xc0/+0xc4, so summiert 0x478600 die Kräfte); für die Projektion nimmt der Code aber +0xb0 und +0xc0,
// also die x-Komponenten beider Achsen: (ax - Gier * y) * vorn.x + (Gier * x + ay) * quer.x. Bei gelenkten Rädern
// ist das ax cos - ay sin statt ax cos + ay sin.
inline float contact_long_accel(float ax, float ay, float yaw, Vec3 attach, Vec3 axis_forward, Vec3 axis_lateral) {
    return (ax - yaw * attach.y) * axis_forward.x + (yaw * attach.x + ay) * axis_lateral.x;
}

// DriveTrain::ApplyClutchTorque 0x46e020: Anteil des Rads b am Achsmoment (vorn b = Rad 1, hinten b = Rad 2).
// p = 0.35 (0x700044), wenn beide Räder aufliegen, sonst 0.5. Startimpuls CarState+0x3c8 = 1 gibt 1 - p, = 2 gibt p
// (0x46e096..0x46e0b9). Sonst omega_b / (omega_a + omega_b), unter p auf 1 - 0.35/2, über 1 - p auf 0.35/2; bei
// |Summe| unter 1e-5 die Hälfte.
float axle_share(float omega_a, float omega_b, bool both_in_contact, int pulse_count);

class PropBody;
class TrackCollision;
struct BodyTouch;

// The two vehicle physics of the original, car+0x28 (0x426110): the full one (PhysMov, 0x476840) and the simple one
// that opponents and hit traffic drive with (MellowMover, 0x4740d0, vehicle_mellow.cpp).
enum class Mover : uint8_t { Full, Mellow };

class Vehicle {
public:
    static constexpr float kSubstepTarget = 0.0044f;  // 0x6ffe14: n = int(dt / 0.0044) + 1 (0x4774a0)

    // Kopiert info. ground muss das Fahrzeug überleben.
    Vehicle(const CarInfo& info, const GroundSource& ground);

    // Setzt das Auto stehend auf den Boden unter position (Modellursprung), Blickrichtung heading
    // (rad, 0 = +x, gegen den Uhrzeiger), und lässt die Federn einschwingen.
    // speed (m/s, above 0): the car rolls ahead in neutral with turning wheels, as after a reset in the race
    // (0x427c50).
    void reset(Vec3 position, float heading, float speed = 0);
    // Prüfhilfe Test-Pilot (game/race_simulation.h): wie reset, dazu Geschwindigkeit speed (m/s) in Blickrichtung,
    // damit Tacho, Kamera und Rennlogik ein fahrendes Auto sehen. Keine Fahrphysik.
    // in_gear: dazu passender Gang, Motordrehzahl und drehende Räder statt Leerlauf (ohne bleibt es beim Stand von
    // reset, so misst game/racing_line).
    void glide(Vec3 position, float heading, float speed, bool in_gear = false);

    // Ein Bild. Bei gleichem dt und gleichen Eingaben bitgenau wiederholbar.
    void step(const VehicleControls& controls, float dt);

    // Changes the physics (0x426110). Body, wheel speeds, gear and engine speed go on, the springs start anew.
    void set_mover(Mover m);
    Mover mover() const { return mover_; }

    // A contact of the body with a wall polygon: the car's hull against the 1 m slab behind the face (0x46a440,
    // 0x473480). false if they are apart. `normal` points from the wall to the car, `point` is relative to the
    // centre of mass in world directions.
    struct WallContact {
        Vec3 normal;
        float depth = 0;
        Vec3 point;
        bool upright = false;  // face steeper than kWallNormalZ
    };
    bool wall_contact(const Vec3* corners, int count, Vec3 face_normal, WallContact& out) const;
    // Radius of the hull around the centre of mass.
    float hull_radius() const { return hull_->radius; }
    // What the car runs into: a track polygon or a street prop that holds like a wall.
    struct FixedBody {
        bool upright_wall = false;  // track polygon steeper than kWallNormalZ
        uint32_t prop_surface = 0;  // of a street prop
        bool train = false;         // counts as a vehicle, but nothing stops it
        Vec3 velocity = {};         // of the train
    };
    static constexpr FixedBody upright_wall() { return {true, 0}; }
    // Bounce and friction of the car against a FixedBody, `material` holds the larger values of both.
    [[nodiscard]] rigid::ContactMaterial against_fixed(rigid::ContactMaterial material) const;
    // Wall contact: push the car `depth` metres out along normal (horizontal part only) and take away the speed into
    // the wall (Contact::ResolveImpulse 0x46bae0). Without `point` the deepest points of the hull take the impulse.
    // Returns the size of the impulse (0 if the car already moves away).
    float resolve_contact(Vec3 normal, float depth, const Vec3* point = nullptr, FixedBody other = upright_wall());

    // The body against the road and ceilings, right after step() and before anything else moves the car
    // (road_contacts.cpp).
    void meet_road(const TrackCollision& collision);
    [[nodiscard]] float road_impulse() const { return road_impulse_; }  // the largest one of the last meet_road

    // Car against car: overlap of the two hulls (hull_overlap), impulse as Contact::ResolveImpulse 0x46bae0 between
    // two CarCollisionBody. True if the cars touched; impulse gets the size of the impulse (0 while they move
    // apart), as 0x465830 passes it to the crash camera 0x465d00.
    static bool collide(Vehicle& a, Vehicle& b, float* impulse = nullptr);
    // Car against a part of the train, a body on rails (vehicle_contacts.cpp). frame: its place in the world, the
    // rows are the axes of the hull and its origin. Returns the size of the impulse, 0 without contact.
    float collide_with_train(const ConvexHull& hull, const Mat4& frame, Vec3 velocity);
    // Car against a street prop, dt: the step both have just moved by. The prop comes loose or, below its limit, holds
    // the car like a post. vehicle_props.cpp.
    bool collide(PropBody& prop, float dt, PropContact* contact = nullptr);

    // A car of another game (vehicle_motion.cpp). The wheels keep their springs, the tank its contents.
    [[nodiscard]] VehicleMotion motion() const;
    void set_motion(const VehicleMotion& m);
    void set_pose(Vec3 center_of_mass, Vec3 forward, Vec3 left);

    // Contacts that pushed the car since the last call (walls; car against car is noted on car a only).
    BodyContacts take_contacts() { return std::exchange(contacts_, {}); }
    // The same for the body on the road. Apart, so that a car that slides on its roof does not crowd out the walls.
    BodyContacts take_road_contacts() { return std::exchange(road_contacts_, {}); }
    // Ends that touched a wall, a car, a prop or the train since the last call, also without an impulse.
    EndTouches take_end_touches() { return std::exchange(end_touches_, {}); }
    // Impulses on this car since the last call, for the damage one sees (scene/car_damage).
    BodyHits take_hits() {
        const BodyHits h = hits_;
        hits_.count = 0;
        return h;
    }

    // Zustand
    Vec3 position() const;  // Modellursprung in der Welt
    Vec3 center_of_mass() const { return body_.pos; }
    float heading() const;  // atan2 der Vorwärtsachse
    Vec3 velocity() const { return body_.vel; }
    Vec3 angular_velocity() const { return body_.omega; }
    float yaw_rate() const { return body_.omega.z; }
    float speed() const;                                           // |v| in m/s (CarState+0x394)
    float forward_speed() const;                                   // v entlang der Fahrzeugachse (CarState+0x390)
    float forward_acceleration() const { return forward_accel_; }  // m/s², 0x429cc0
    float slip_angle() const;  // Blickrichtung minus Fahrtrichtung, rad (CarState::GetSlipAngle 0x464ed0)
    Vec3 forward() const { return body_.axis[0]; }
    Vec3 left() const { return body_.axis[1]; }
    Vec3 up() const { return body_.axis[2]; }
    bool grounded() const { return wheels_on_ground_ > 0; }
    int wheels_on_ground() const { return wheels_on_ground_; }  // CarState+0x38c
    // Just hit a wall hard with a front wheel on the ground and the full physics: what a computer driver answers with
    // full lock (0x45f200).
    [[nodiscard]] bool just_hit_wall() const;
    int reset_state() const { return reset_state_; }  // car+0x38: 0 normal, 1 impact, 2 contact

    int gear() const { return drivetrain_.gear - 1; }  // -1 R, 0 N, 1..n (intern 0 R, 1 N, 2.. wie 0x46d9f0)
    bool shifting() const { return drivetrain_.target != drivetrain_.gear || drivetrain_.state != 3; }
    float rpm() const;
    float engine_output() const { return engine_torque_; }  // Motormoment des letzten Schritts, kN*m
    float clutch() const { return drivetrain_.clutch; }
    float steer_angle() const { return steering_.degrees() * kDegToRad; }  // Lenkeinschlag (Mittelwert der Vorderräder)
    float shift_up_rpm(int gear) const;                                    // Schaltdrehzahl nach 0x46d1c0, gear 1..n
    float downshift_floor_rpm(int gear) const;  // Automatik 0x46e5b0: unter dieser Drehzahl in gear (2..n) zurück
    int performance_class() const { return measure_.car_class; }  // RideInfo+0x424, 0 schnellste bis 3 (0x57f2b0)
    // The career gives its opponents the player's class (0x57f700 writes RideInfo+0x424 last).
    void set_performance_class(int c) { measure_.car_class = c; }
    float performance_measure() const { return measure_.value; }  // RideInfo+0x428, Integral der Klasse
    float measure_to_100_mph() const { return measure_.to_100_mph; }
    float theoretical_top_speed() const { return measure_.top_speed; }  // m/s
    int launch_pulses() const { return pulse_.count; }
    bool rest_damping() const { return body_.rest_damping; }  // Ruhedämpfung body+0x130 im letzten Bild
    int clutch_state() const { return drivetrain_.state; }    // DriveTrain+0x44: 0 öffnet, 1 offen, 2 schließt, 3 zu
    // Nitro (CarState+0x3b0..+0x3bc, Ticks zu 4000 je s): brennt gerade bzw. Vorrat und Rest in Sekunden.
    bool nitrous_on() const { return nitro_.start != 0; }
    float nitrous_total() const { return float(nitro_.total) * kNitroTick; }
    float nitrous_left() const { return float(nitro_.remaining) * kNitroTick; }
    void stop_nitrous() {  // CarState::StopNitrous 0x465530 (die KI im Drag bei heißem Motor)
        if (nitro_.start != 0) nitrous_stop();
    }
    // PhysicsMover 0x479160 mit car+0x404: Faktor auf das Motormoment (Engine+0xa0) und auf Gleit- und Haftgrenze
    // aller Räder (wheel+0x17c); Luftwiderstand body+0x1e8 wirkt bei Serienautos nicht (phys+0x290 = 0).
    void set_power_scale(float s) { power_scale_ = s; }
    float power_scale() const { return power_scale_; }
    // car+0x47c: share of the drag that a car in front takes away (physics/slipstream.h), stays until the next call.
    void set_slipstream(float share) { slipstream_ = share; }
    // The human's car: only its driver (RealDriver, 0x460930 is called from 0x4616a0 alone) narrows the steering after
    // a body contact. AI and traffic steer without that.
    void set_human_driver(bool on) { human_driver_ = on; }
    // Option "Stability Control" (car+0x400, CarState+0x3c0: 0 on, 1 off). On is how the car drives by default; off
    // takes the help away, see docs/module-dynamics.md.
    void set_stability_control(bool on) { stability_control_ = on; }
    bool stability_control() const { return stability_control_; }
    float slipstream() const { return slipstream_; }
    // Entwicklerschalter Über-Auto (-overcar, nicht aus Speed.exe): Faktor auf das Motormoment und auf die Reifenkräfte
    // (Seitenführung und Haftgrenzen). 1 = wie das Spiel. Mit mehr Griff richtet es sich außerdem selbst auf
    // (level_boosted).
    void set_boost(float power, float grip) {
        boost_power_ = power;
        boost_grip_ = grip;
    }
    float boost_power() const { return boost_power_; }
    float boost_grip() const { return boost_grip_; }
    // Rennart und Schwierigkeit [0x78a3fc] (0 leicht bis 2 schwer, Spalte der Drift-Gierdämpfung). Schaltet
    // Grundgriff, Heckhilfe, Gegenlenktabelle, Drift-Gierdämpfung 0x479350 und die Drag-Teile von 0x4774a0,
    // 0x46cff0 und 0x479290. Die Fahrdaten für den Drift baut upgraded(..., DriveMode::Drift).
    void set_mode(DriveMode mode, int difficulty);
    DriveMode mode() const { return mode_; }
    // Vor dem Start (Spielzustand 2 und 3, PhysicsMover 0x477e09..0x477f1b): Nach jedem Teilschritt löscht das
    // Original den Impuls body+0x70, solange PhysicsMover+0x68 gesetzt ist. Gas bis 0.5 hält fest und spannt die
    // Freigabe (+0x69); Gas darüber gibt das Auto, wenn +0x69 und +0x6c es zulassen, für 0.4 bis 0.55 s frei
    // (+0x6c = 2). Motor, Kupplung und Räder laufen frei (Gas lässt die Räder durchdrehen). Ab dem Start (Zustand 4)
    // ohne Wirkung. Die Startlinie (set_start_line) hält vor dem Start zusätzlich auf Leerlauf und Bremse 1.
    void set_pre_race(bool on) { pre_race_ = on; }
    bool held_at_start() const { return pre_race_ && hold_.held; }

    // Start line (RealDriver 0x4607f0/0x461510), every race mode: while on, neutral and brake 1, the throttle stays
    // free; switching it off engages first gear (manual) or the automatic. In drag the heat clock also stands and the
    // start is rated as a shift.
    void set_start_line(bool on);

    // Drag (physics/drag_shift.h, docs/module-drag.md), wirkt nur mit set_mode(DriveMode::Drag).
    void set_drag_factors(float window, float clutch);  // DriveTrain+0xd8 und +0xdc
    // Bereiche der zufälligen Schaltversätze (+0xc8..+0xd4, 0x46d760), im Drag je nach Können der KI.
    void set_shift_offsets(float up_lo, float up_hi, float down_lo, float down_hi);
    float shift_quality() const { return drivetrain_.launch; }    // DriveTrain+0x68: -1 .. 1
    float shift_window() const;                                   // Schaltfenster des Gangs mal Faktor, für das HUD
    float engine_heat() const { return heat_.heat; }              // Engine+0x8c
    bool engine_blown() const { return heat_.blown; }             // Engine+0x94
    bool foot_clutch() const { return drivetrain_.foot_clutch; }  // the driver works the clutch himself
    bool missed_shift() const { return drivetrain_.missed_shift > 0; }  // gear change with the clutch engaged, 0.45 s
    void set_engine_heat(float h) { heat_.heat = h; }                   // Totalschaden: 1.5 (0x465d00)

    const WheelState& wheel(int i) const { return view_[static_cast<size_t>(i)]; }
    // Sum of all bump stop impulses since the start (bottom_out, t*m/s). The original sums them per frame in
    // car+0x330 (0x476240) for the landing effects; a reader takes the difference.
    float bottom_out_total() const { return bottom_out_total_; }
    const CarInfo& info() const { return info_; }

    // Weltmatrix des Modells (Zeilenvektoren wie D3D): Zeilen vorn, links, oben, Modellursprung.
    // Enthält Wanken, Nicken und Einfedern der Karosserie.
    Mat4 world_matrix() const;
    // Weltmatrix eines Rads: Zeilen vorn (mit Lenkwinkel), links, oben, Radmitte; ohne Raddrehung.
    Mat4 wheel_matrix(int i) const;

private:
    static constexpr float kDegToRad = 3.14159265f / 180.0f;

    struct Body {                             // RigidBody 0x584800
        Vec3 pos;                             // +0x20
        Vec3 axis[3];                         // +0x30: Zeilen vorn, links, oben (Welt)
        Vec3 momentum;                        // +0x70
        Vec3 ang_momentum;                    // +0x80
        float rest = 0;                       // +0x90
        Vec3 vel, omega;                      // +0xa0, +0xc0
        Vec3 force, torque;                   // +0x110, +0x120
        float mass = 0, inv_mass = 0;         // +0x144, +0x148
        float inv_inertia[3][3] = {};         // +0x150
        float inv_inertia_ground[3][3] = {};  // +0x190
        bool use_ground_inertia = true;       // +0x138
        bool damp_spin = true;                // +0x134
        bool rest_damping = true;             // +0x130
        float yaw_cap = 0;                    // +0x1e0
    };
    struct Wheel {  // Wheel 0x5868e0 und Suspension 0x5883e0 zusammen
        // Rad
        float angle = 0, omega = 0;      // +0x24, +0x28 (Zustand)
        float radius = 0, inertia = 0;   // tire+0x10, +0x2c
        float torque = 0;                // +0x108
        int locked = 0;                  // +0x10c
        int direction = 1;               // +0x110: 0 nur vorwärts, 1 frei, 2 nur rückwärts
        float avg_torque = 0;            // +0x114
        float fx = 0, fy = 0;            // +0x118, +0x11c
        Vec3 world_force;                // +0x120
        Vec3 contact;                    // +0x130
        Vec3 normal{0, 0, 1};            // +0x140
        bool sliding = false;            // +0x154
        bool in_contact = false;         // +0x155
        float load = 0;                  // +0x158
        float slip = 0;                  // +0x160 (je Teilschritt zurückgesetzt)
        float slip_hold = 0;             // +0x164 (bleibt stehen, DriveTrain 0x46d830)
        float grip_use = 0;              // +0x168
        float brake = 0, handbrake = 0;  // +0x170, +0x174
        float grip_scale = 1;            // +0x178
        float slide_scale = 1;           // +0x180
        int surface = 0;  // +0x150 Belag (physics/surface_table): Driftfaktor der Hinterräder (0x479350), sonst 1
        float slip_angle = 0;
        Vec3 local_axis[3];  // +0xb0: Radachsen im Fahrzeugsystem (mit Lenkung)
        Vec3 world_axis[3];  // +0x70
        Vec3 hub;            // +0xa0
        Vec3 hub_velocity;   // +0xf0
        int axle = 0;  // 0 front, 1 rear; replaces the original tire+0x18 / susp+0x14 pointers for safe value copies
        // Federbein
        int partner = 0;              // +0x18 (Stabilisator)
        Vec3 attach;                  // +0x90: Radposition minus Schwerpunkt
        float preload = 0;            // +0x88
        float x = 0, x_rate = 0;      // +0x1c, +0x20
        float spring_force = 0;       // +0x24
        bool spring_contact = false;  // +0x80
        int steer_index = -1;         // +0xac: Lenkmatrix 0 oder 1, -1 = ungelenkt
    };
    struct Engine {                // Engine 0x46c7c0
        float omega = 0;           // +0x14 (Zustand)
        float throttle = 0;        // +0x78
        float reaction = 0;        // +0x7c Gegenmoment der Kupplung
        float throttle_scale = 1;  // +0x80
        float limiter_until = 0;   // +0x9c
    };
    struct DriveTrain {                        // DriveTrain 0x46d390
        float clutch = 1;                      // +0x14 (Zustand)
        int target = 2;                        // +0x38
        int gear = 2;                          // +0x3c
        int state = 3;                         // +0x44: 0 öffnet, 1 offen, 2 schließt, 3 geschlossen
        int pending = 0;                       // +0x48
        float shaft_omega = 0;                 // +0x4c
        float last_slip_rpm = 0;               // +0x58
        float launch = 0;                      // +0x68
        float clutch_torque = 0;               // +0x70
        bool hold_open = false;                // +0x74: Kupplung offen halten (Handbremse im Drift, 0x4617a0)
        float up_offset = 0, down_offset = 0;  // +0x78, +0x7c
        std::array<float, 10> up_rpm{};        // +0x80
        std::array<float, 10> down_rpm{};      // +0xa4
        bool foot_clutch = false;              // +0x60 == 3: the clutch follows the driver's pedal
        float missed_shift = 0;                // +0x5c: time of a gear change without the clutch, 0 = none
        float engaged_rpm = 0;                 // +0x6c: engine speed while the clutch was last closed
        float idle_brake = 0;                  // +0xe4
        const float* row = nullptr;            // +0x1c: Zeile der Tabelle 0x6f0fc0 nach Antriebsart
    };

    struct Mellow;  // the simple physics on the state of this car, vehicle_mellow.cpp

    void pedals(const VehicleControls& c);
    void drive_frame(float dt);
    void mellow_frame(float dt);
    void move(float dt);  // with the physics the car has now
    void settle();        // of the full physics: parts, bump stops and forces of a new state
    void refit_parts();   // the same with the physics the car has now
    [[nodiscard]] BodyPose pose() const;
    void take_road_contact(BodyPath& path, const RoadTouch& touch, uint32_t polygon, rigid::ContactMaterial material);
    void frame_setup(float dt);
    void integrate(float h);
    void derivative_body(Vec3& dpos, Vec3 daxis[3], Vec3& dp, Vec3& dl, float& drest) const;
    void aux_all();
    void aux_body();
    void aux_wheel(Wheel& w);
    void aux_suspension(Wheel& w);
    void aux_engine();
    void aux_drivetrain();
    void bottom_out();
    [[nodiscard]] bool bottom_out_impulses();
    void aero_forces();
    void post_step();
    void solve_contacts();
    void tire_forces(Wheel& w);
    void tire_clamp(Wheel& w);
    void lock_test(Wheel& w, float limit);
    float lateral_curve(const Wheel& w, float load, float slip_abs) const;
    float engine_torque_now() const;
    float shaft_speed() const;
    float shaft_accel() const;
    float driven_slip() const;
    void apply_clutch_torque(float t);
    void clutch_torques();
    void clutch_iteration();
    void engine_drag_limit();
    bool idling() const;
    void sync_wheels_to_engine(float engine_omega);
    void auto_gearbox(int request);
    void foot_gearbox(int request);
    void driver_clutch(const VehicleControls& c);
    void aux_foot_drivetrain();
    void shift_boost();
    void sync_engine_and_wheels();
    float handbrake_with_boost(float handbrake, float slip, float mph) const;
    float rear_grip_gain() const;
    float yaw_torque_cap() const;
    float free_rear_grip(const Wheel& w) const;
    void rate_shift(float rpm);
    void random_offsets();
    void steering(const VehicleControls& c, float dt);
    float steer_word_angle() const;
    void launch_pulse(float dt);
    void drift_yaw_damping();
    void front_drive_assist();
    void level_boosted();
    void drag_pitch();
    bool drag_nitro_kick() const;
    void nitrous_update(bool press);
    void nitrous_stop();
    int64_t ticks() const { return int64_t(time_ * 4000.0f); }    // float: the same on every system
    float hold_at(const PropBody& prop, const BodyTouch& touch);  // vehicle_props.cpp
    float collision_inv_mass() const;
    float collision_inertia_scale() const;
    float collision_term(Vec3 r, Vec3 n) const;
    Vec3 apply_fixed_impulse(Vec3 r, Vec3 impulse);  // returns the arm it used
    void apply_collision_impulse(Vec3 r, Vec3 impulse);
    void note_end_touch(Vec3 r);  // r: from the centre of mass, world axes
    Vec3 crash_arm(Vec3 r) const;
    void shift_horizontal(Vec3 d);
    Vec3 to_body(Vec3 world) const;  // a direction in world axes seen in body axes
    const TireInfo& tire_of(const Wheel& w) const { return w.axle == 0 ? info_.front_tire : info_.rear_tire; }
    const SuspensionInfo& susp_of(const Wheel& w) const { return info_.suspension[static_cast<size_t>(w.axle)]; }
    void refresh_state();
    void update_reset_state();
    void body_switches();  // damping, ground inertia and aero switches of the frame
    void to_world(Vec3 local, Vec3& out) const;
    const rigid::Matrix3& inv_inertia() const;  // in model axes, the one that counts now (+0x138)
    Vec3 omega_from(Vec3 l) const;

    Mover mover_ = Mover::Full;
    CarInfo info_;
    std::shared_ptr<const ConvexHull> hull_;  // body axes, origin at the centre of mass
    const GroundSource& ground_;
    std::array<float, 9> torque_curve_{};

    Body body_;
    std::array<Wheel, 4> w_{};
    Engine engine_;
    DriveTrain drivetrain_;
    std::array<WheelState, 4> view_{};

    float time_ = 0;            // eigene Uhr statt DAT_0073ad34 * 0.00025 (Begrenzer)
    float h_ = 0;               // laufender Teilschritt (0x6f0738)
    float handbrake_ramp_ = 1;  // this+0x7c
    Steering steering_;
    static constexpr double kNeverHit = -1.0e9;
    double last_collision_time_ = kNeverHit;  // [[car+0x3c]+0x14c], time of the last body contact
    WallHit wall_hit_;
    BodyPose step_start_;  // of the last step
    float step_dt_ = 0;
    float road_impulse_ = 0;
    std::vector<HeldSide> held_sides_;
    bool human_driver_ = false;
    bool stability_control_ = true;
    int gear_request_ = -1;                           // RealDriver+0x1d4: -1 Automatik, 0 R, 2.. Gang
    bool reverse_latch_ = false;                      // RealDriver+0x2b0
    float throttle_ = 0, brake_ = 0, handbrake_ = 0;  // RealDriver+0x1dc, +0x1e4, +0x1e0
    float engine_torque_ = 0;
    int wheels_on_ground_ = 0;
    BodyContacts contacts_, road_contacts_;
    BodyHits hits_;
    EndTouches end_touches_;
    float bottom_out_total_ = 0;  // only read by the effects, never by the physics
    float forward_speed_ = 0;
    PerformanceMeasure measure_;
    static constexpr float kNitroTick = 0.00025f;  // 0x6cca38
    struct NitroTank {                             // CarState+0x3b0..+0x3bc
        int32_t total = 0;                         // +0x3b0
        int32_t per_shot = 0;                      // +0x3b4
        int32_t remaining = 0;                     // +0x3b8
        int64_t start = 0;                         // +0x3bc: Uhr beim Zünden, 0 = aus
    } nitro_;
    float power_scale_ = 1;                   // car+0x404 (Gummiband)
    float slipstream_ = 0;                    // car+0x47c
    bool aero_active_ = true;                 // PhysicsMover+0x50+0x30, off in reset state car+0x38 == 1
    int reset_state_ = 0;                     // car+0x38: 0 normal, 1 impact, 2 contact (0x42a530)
    int collision_contacts_ = 0;              // [car+0x3c]+0x1c: active collision contacts in this frame
    double reset_timer_ = 0;                  // car+0x4cc: timestamp for the 0.1 s after an impact
    float boost_power_ = 1, boost_grip_ = 1;  // Über-Auto
    DriveMode mode_ = DriveMode::Street;
    int difficulty_ = 1;       // [0x78a3fc]
    Vec3 vel_prev_;            // Geschwindigkeit am Ende des letzten Bilds
    float forward_accel_ = 0;  // Car::GetForwardAcceleration 0x429cc0: car+0x80 (0x426930) mal car+0x90
    // Stand am Bildende (CarState 0x4789d0, Car-Matrix), gilt in den Teilschritten des nächsten Bilds.
    float frame_slip_ = 0;  // CarState::GetSlipAngle 0x464ed0
    float frame_yaw_ = 0;   // CarState+0x98
    Vec3 frame_axis_[3];    // car+0x90, +0xa0, +0xb0
    Vec3 frame_velocity_;   // car+0x70
    struct LaunchPulse {    // CarState+0x3c8..+0x3d4 (0x479640)
        int count = 0;      // +0x3c8: verbleibende Takte
        float timer = 0;    // +0x3cc: Restzeit des Takts
        float factor = 1;   // +0x3d0: Griff der gepulsten Seite
        float calm = 0;     // +0x3d4: Zeit ohne durchdrehendes Rad
    } pulse_;
    uint32_t rng_ = 0x2d0;     // Zufallszustand wie DAT_007361f8+0x2d0, je Auto fest
    bool pre_race_ = false;    // Spielzustand 2/3 (*[0x736194] in 2..3): Halten vor dem Start
    struct StartHold {         // PhysicsMover+0x60..+0x6c, Konstruktor 0x476f59
        int64_t duration = 0;  // +0x60: Freigabe in Ticks (4000 je s)
        int64_t since = 0;     // +0x64: Uhr beim Freigeben
        bool held = true;      // +0x68
        bool pressed = true;   // +0x69
        int releases = 2;      // +0x6c
    } hold_;
    void pre_race_hold();
    float random_range(float lo, float hi);
    // Drag
    drag::EngineHeat heat_;
    float boost_start_ = 0;                       // DriveTrain+0x64: Beginn des Schubs nach dem Schalten, 0 = keiner
    float window_factor_ = 1;                     // +0xd8
    float clutch_factor_ = 1;                     // +0xdc
    float offset_range_[4] = {-100, 0, -100, 0};  // +0xc8..+0xd4
    bool start_line_ = false;
    bool start_released_ = false;
};

}  // namespace nfsu
