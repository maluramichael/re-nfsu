#pragma once
// Was die Kamera vom Auto liest. Die Felder tragen die Offsets des Rennauto-Objekts in Speed.exe, aus dem die
// Kameramover lesen (CubicCameraMover 0x48bcb0, JumpCamTrigger 0x426930, JumpCamPredict 0x429cf0).
// Entkoppelt von Vehicle, damit auch KI-Autos, Wiederholungen und Tests gehen.
#include <array>

#include "core/math.h"

namespace nfsu {

class Vehicle;

struct ChaseTarget {
    Vec3 position;          // car+0x60 (Rahmen der Verfolgerkamera: car+0x50, vermutet dieselbe Stelle)
    Vec3 forward{1, 0, 0};  // car+0x90 Zeile 0
    Vec3 left{0, 1, 0};     // car+0xa0 Zeile 1 (vermutet "links" wie die Physik)
    Vec3 up{0, 0, 1};       // car+0xb0 Zeile 2
    Vec3 velocity;          // car+0x70, m/s (dreidimensional)
    // Für Quellen, die nur die waagrechte Geschwindigkeit kennen: Ist das gesetzt, ergänzt die Kamera velocity.z
    // aus der Höhenänderung je Bild (eigene Ergänzung, im Spiel ist car+0x70 3D). Vehicle liefert 3D, also aus.
    bool velocity_horizontal_only = false;
    // car+0x80: (v - v_vorher) / dt, je Bild gebildet (0x426930). Ohne Angabe bildet die Kamera sie selbst.
    Vec3 acceleration;
    bool has_acceleration = false;
    float route_distance = 0;  // car+0x814: m on the race route
    float speed = -1;          // car+0x3d4 in m/s; < 0: |velocity|
    int wheels_on_ground = 4;  // car+0x3cc, 0..4
    bool nitrous = false;      // nitrous is burning (0x465430)
    bool crashed = false;      // car+0x38: Crash-Zustand (gesetzt ab Stoß 30, 0x465d00)
    bool wrong_way = false;    // ctrl+0x4ac: Falschfahrt, sperrt die Sprungkamera
    int surface = -1;          // Oberflächenart unter dem Auto (0x440a40); < 0: die Kamera fragt die Kollision

    // Für die Flugvorhersage 0x429cf0 (aus CarTypeInfo, über car+0x20).
    float mass = 1.2f;                    // phys+0x110, t
    float downforce = 0;                  // phys+0x264 + phys+0x268
    std::array<Vec3, 4> wheel_bottoms{};  // Radmitte minus Radius (phys+0x10 + i*0x30, Radius +0x10), Auto
    // Für den Mindestabstand des Auges (0x483b90: max(|info+0x100|, |info+0xf0|) + 0.7). Vermutet: halbe Länge.
    float half_extent = 2.2f;
};

// Füllt alles außer acceleration, crashed, wrong_way und surface aus der Fahrphysik.
ChaseTarget chase_target_of(const Vehicle& vehicle);

}  // namespace nfsu
