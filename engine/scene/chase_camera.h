#pragma once
// Verfolgerkamera nach CubicCameraMover (Typ 0x11, Standard im Rennen, Update 0x48bcb0).
// Quellen: Caliko06 docs/re/camera.md (Abschnitte 4, 5, 7), camera_chase.md, camera_speed.md.
// Belegt: Zeilen je Auto (Entfernung, Höhe, seitlich, Neigungswort), FOV-Tabelle 0x6fbdf4, Blickrichtung als
// Mischung aus Fahrzeugachse und Fahrtrichtung über die Kurve 0x705b20 (8..13 m/s, Gewicht f²),
// Nivellierung der Neigung über 2 s nach einem Schnitt. Vermutet: Glättung (die 10.0 aus 0x48afd0 als Rate),
// Bodenabstand des Auges (MinGapTopology 0x483b90 ist nicht nachgerechnet).
#include <array>

#include "core/math.h"
#include "physics/car_info.h"

namespace nfsu {

class GroundSource;
class Vehicle;

// Was die Kamera vom Auto braucht. Entkoppelt von Vehicle, damit auch KI-Autos oder Wiederholungen gehen.
struct ChaseTarget {
    Vec3 position;
    Vec3 forward{1, 0, 0};
    Vec3 left{0, 1, 0};
    Vec3 up{0, 0, 1};
    Vec3 velocity;
};

ChaseTarget chase_target_of(const Vehicle& vehicle);

class ChaseCamera {
public:
    explicit ChaseCamera(const CarInfo& car);

    // POV-Code 0 fern, 1 nah, 2 Haube, 3 Stoßstange, 4 hoch (camera.md Abschnitt 4, Namen vermutet).
    void set_pov(int pov);
    int pov() const { return pov_; }
    void cycle_pov();  // 0 -> 1 -> 4 -> 2 -> 3 -> 0 (Reihenfolge vermutet; Original: Optionen 0x758938)

    // Optional: Boden, damit das Auge nicht darunter rutscht.
    void set_ground(const GroundSource* ground) { ground_ = ground; }

    // Kameraschnitt: Glättung neu, Neigung baut sich über 2 s ab (mover[0x13] = Uhr, camera_chase.md).
    void cut();

    void update(const ChaseTarget& target, float dt);

    Vec3 eye() const { return eye_; }
    Vec3 look_target() const { return target_; }
    Mat4 view() const;
    // Vertikales Sichtfeld in rad. Die Tabelle 0x6fbdf4 gilt waagrecht bei 4:3 (camera_speed.md); wie das
    // PC-Spiel (Hor+) bleibt das vertikale Feld bei breiteren Bildern gleich.
    float fov_y() const;

private:
    CameraRow row_for(int pov) const;

    std::array<CameraRow, 5> rows_{};
    int pov_ = 0;
    const GroundSource* ground_ = nullptr;
    bool fresh_ = true;
    float since_cut_ = 0;
    Vec3 look_dir_{1, 0, 0};
    Vec3 eye_, target_;
};

}  // namespace nfsu
