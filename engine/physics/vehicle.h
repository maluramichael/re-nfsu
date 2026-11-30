#pragma once
// Fahrphysik des Spielerautos.
// Vorbild ist PhysicsMover 0x4774a0 aus Speed.exe (Caliko06 docs/re/physics.md, accel.md, tuning.md):
// Motor 0x46cff0, Getriebe 0x46d1c0/0x46dfa0, Reifen 0x587330/0x587740/0x587830, Hinterachshilfe 0x4773f0,
// Lenkgrenze 0x460a80. Was die Notizen belegen, steht mit Adresse im Code. Was fehlt (Federung, Radträgheit,
// Schwerpunkthöhe, Automatiklogik), ist eigenes Modell und im Kommentar als "vermutet" markiert.
//
// Koordinaten: Welt Z oben (Caliko06 track.md). Fahrzeug: x vorn, y links, z oben, Ursprung im
// Bezugspunkt der Radpositionen aus CarTypeInfo. Einheiten wie im Spiel: Masse t, Kraft kN, Moment kN*m,
// dann ist kN/t = m/s².
#include <array>

#include "core/math.h"
#include "physics/car_info.h"
#include "physics/ground.h"

namespace nfsu {

// Eingaben eines Fahrers (Spieler oder später KI), Werte wie Controls +0x1dc/+0x1e0/+0x1e4 (physics.md).
struct VehicleControls {
    float throttle = 0;   // 0..1
    float brake = 0;      // 0..1
    float steer = 0;      // -1..1, positiv = links
    float handbrake = 0;  // 0..1
    int shift = 0;        // +1 hoch, -1 runter: einmalige Anforderung je Tastendruck
    bool automatic = true;
};

struct WheelState {
    Vec3 contact;             // Aufstandspunkt in der Welt
    bool front = false;       // Klassifikation über das Vorzeichen der Radposition, nicht den Index
    bool left = false;
    float drive_share = 0;    // Anteil am Antriebsmoment (0, 0.5 je Achse * Split)
    bool grounded = false;
    float load = 0;           // kN
    float steer = 0;          // rad
    float slip_angle = 0;     // rad
    float slip_speed = 0;     // r*omega - v_längs in m/s (wheel+0x160)
    float grip_scale = 1;     // wheel+0x178
    float grip_use = 0;       // |F| / Haftgrenze (wheel+0x168)
    bool sliding = false;     // Gleitzweig von 0x587330 (wheel+0x154)
    bool locked = false;      // blockiert durch Bremse (wheel+0x10c)
    float spin_angle = 0;     // Drehwinkel für die Darstellung, rad
    float force_x = 0, force_y = 0;  // Kraft im Fahrzeugsystem, kN
};

class Vehicle {
public:
    static constexpr float kSubstep = 1.0f / 240.0f;  // innerer Schritt (Original: dt/n in 0x46aa40)

    // Kopiert info. ground muss das Fahrzeug überleben.
    Vehicle(const CarInfo& info, const GroundSource& ground);

    // Setzt das Auto stehend auf den Boden unter position, Blickrichtung heading (rad, 0 = +x, gegen den Uhrzeiger).
    void reset(Vec3 position, float heading);

    // Ein Zeitschritt. Bei festem dt und gleichen Eingaben bitgenau wiederholbar.
    void step(const VehicleControls& controls, float dt);

    // Kontakt mit einer Wand von außen (Streckenkollision, TrackCollision::sphere_contacts): schiebt das Auto
    // waagrecht um depth entlang normal heraus und nimmt die Geschwindigkeit in die Wand hinein weg.
    // Eigenes Modell: Wie Speed.exe auf Wände reagiert (Aufrufer von 0x440e00/0x440d30), ist nicht verfolgt.
    void resolve_contact(Vec3 normal, float depth);

    // Zustand
    Vec3 position() const { return position_; }  // Bezugspunkt (Ursprung der Radpositionen) in der Welt
    float heading() const { return heading_; }
    Vec3 velocity() const { return velocity_; }
    float yaw_rate() const { return yaw_rate_; }
    float speed() const;          // |v| in m/s (CarState+0x394)
    float forward_speed() const;  // v entlang der Fahrzeugachse (CarState+0x390)
    float slip_angle() const;     // Fahrtrichtung minus Blickrichtung, rad (0x464ed0)
    Vec3 forward() const { return forward_; }
    Vec3 left() const { return left_; }
    Vec3 up() const { return up_; }
    bool grounded() const { return grounded_; }

    int gear() const { return gear_; }  // -1 R, 0 N, 1..n
    bool shifting() const { return shift_target_ != gear_; }
    float rpm() const { return rpm_; }
    float engine_output() const { return engine_output_; }  // Motormoment (negativ = Motorbremse), kN*m
    float clutch() const { return clutch_; }
    float steer_angle() const { return steer_angle_; }  // Radeinschlag vorn, rad
    float shift_up_rpm(int gear) const;                 // Schaltdrehzahl nach 0x46d1c0

    const WheelState& wheel(int i) const { return wheels_[static_cast<size_t>(i)]; }
    const CarInfo& info() const { return info_; }

    // Weltmatrix (Zeilenvektoren wie D3D): Zeilen vorn, links, oben, Position.
    Mat4 world_matrix() const;

private:
    void substep(const VehicleControls& c, float dt);
    void update_steering(const VehicleControls& c, float dt);
    void update_gearbox(const VehicleControls& c, float throttle, float brake, float coupled_rpm, float dt);
    void request_gear(int gear);
    float gear_ratio(int gear) const;
    float engine_torque(float throttle) const;
    float down_shift_rpm(int gear) const;
    void follow_ground(Vec3 previous, float dt);
    void update_orientation();
    void compute_shift_points();

    CarInfo info_;
    const GroundSource& ground_;
    std::array<float, 9> torque_curve_{};

    // Geometrie aus den Radpositionen
    float front_x_ = 0, rear_x_ = 0, track_ = 0;
    float front_axle_share_ = 0.5f;  // statischer Lastanteil vorn
    float final_drive_ = 0;
    float slope_long_ = 0, slope_lat_ = 0;  // Höhenunterschied vorn-hinten und links-rechts des Bodens

    Vec3 position_;
    Vec3 velocity_;
    float heading_ = 0;
    float yaw_rate_ = 0;
    float vertical_speed_ = 0;
    bool grounded_ = true;
    Vec3 forward_{1, 0, 0}, left_{0, 1, 0}, up_{0, 0, 1};
    Vec3 ground_normal_{0, 0, 1};
    float ride_height_ = 0;  // Bezugspunkt über dem Boden (Radradius - Radmitte z)

    float steer_angle_ = 0;
    float steer_input_ = 0;
    float handbrake_ramp_ = 1;  // this+0x7c, 0.5..1 (physics.md)
    float accel_long_ = 0, accel_lat_ = 0;  // gefilterte Beschleunigung für die Lastverlagerung

    int gear_ = 1;
    int shift_target_ = 1;
    float clutch_ = 1;
    float rpm_ = 0;
    float limiter_time_ = 0;  // Restzeit der Zündunterbrechung
    float engine_output_ = 0;  // Motormoment des letzten Teilschritts, kN*m
    std::array<float, 8> shift_up_{};

    std::array<WheelState, 4> wheels_{};
};

}  // namespace nfsu
