#pragma once
// CubicCameraMover: die Standardkamera im Rennen (Speed.exe Typ 0x11; 0x42c670 wählt sie, weil das Byte
// 0x700aa4 im Abbild 1 ist). Nachbau von
//   ctor 0x48afd0, Update 0x48bcb0, SetDesired 0x48b8c0, Blickrichtung 0x48b530, Kamerarahmen 0x48b7a0,
//   SetPOV 0x48b410, Rückblick 0x483370, Übernahme 0x48b460, Klemmen 0x483430,
//   ClipAgainstWorld 0x483b90 mit EnforceMinGapToWalls 0x4838e0 (Wandprüfung nur in den Verfolgeransichten).
//
// Ablauf je Bild (Reihenfolge wie 0x48bcb0):
//   1. Zeiten der Ansicht aus tTable<CubicPovData> (camera_cubic.h), Beschleunigung in den Mittelwert (4 Bilder).
//   2. Alle Nachführer (Sichtfeld, Auge, Blickpunkt, Blickrichtung) einen Schritt dt weiter.
//   3. SetDesired: neue Ziele für das nächste Bild und der Kamerarahmen aus der jetzigen Blickrichtung.
//      Auge = Zeile (Abstand, seitlich, Höhe) + Beschleunigung * v1 (geklemmt v2..v3), Blickpunkt = über dem
//      Auto in Höhe Abstand * tan(Neigung) + Höhe + Beschleunigung * v4 (geklemmt v5..v6), alles im Rahmen.
//   4. Auge und Blickpunkt in die Welt, Rückblick spiegelt x und y, Wandprüfung, Look-at.
// Belegt im Dekompilat und im Maschinencode (capstone auf dem Speicherabbild), Abweichungen stehen an der Stelle.
#include <array>
#include <optional>

#include "physics/car_info.h"
#include "scene/camera_cubic.h"
#include "scene/camera_target.h"
#include "scene/camera_view.h"

namespace nfsu {

class GroundSource;
class TrackCollision;

// Ansichten (Zeilen in CarTypeInfo, Datensatz+0xb60). Namen nach den Zahlen, nicht aus dem Spiel.
enum CameraPov : int {
    kPovFar = 0,     // -5.8 / 1.7
    kPovNear = 1,    // -4.7 / 1.7
    kPovHood = 2,    // +0.72 / 0.79, Neigung 500
    kPovBumper = 3,  // -0.19 / 0.81 / seitlich -0.44; im PC-Spiel nie gewählt (0x42e020 macht 3 zu 0)
    kPovHigh = 4,    // -5.8 / 3.45, Neigung 3040
};
// Verfolgeransichten 0, 1, 4 (vtable+0x24 = 0x48b3c0).
inline bool is_chase_pov(int pov) {
    return pov == 0 || pov == 1 || pov == 4;
}

// Was eine vorige Kamera hinterlässt, damit die neue weich übernimmt (0x483e30, 0x483ea0, 0x483fb0):
// Auge, Blickpunkt und ihre Geschwindigkeiten (Camera::SetCameraMatrix 0x47d070: view+0x1e0, +0x200).
struct CameraHandover {
    Vec3 eye, eye_velocity;
    Vec3 target, target_velocity;
    float fov = 0;
};

class CubicCameraMover {
public:
    explicit CubicCameraMover(const CarInfo& car);

    // 0x48b410: neue Ansicht. Ein Wechsel zwischen Verfolger- und Festansicht lässt die Nachführer springen
    // (mover+0x46), sonst gleitet die Kamera über die Zeiten der neuen Ansicht hinüber.
    void set_pov(int pov);
    int pov() const { return pov_; }
    // vtable+0x14 = 0x483370: mover+0x45, solange die Rückblick-Taste gehalten wird (Ereignis 0x76, 0x431ad8).
    void set_look_back(bool on) { look_back_ = on; }
    bool look_back() const { return look_back_; }
    // Die Augen-/Blickpunkt-Versätze aus der Beschleunigung (mover+0x44, ctor-Argument 5 == 0). Standard an.
    void set_use_acceleration(bool on) { use_acceleration_ = on; }

    // Nächstes Bild wie ein neu angelegter Mover (ctor 0x48afd0): mit handover weich übernehmen, sonst springen.
    // Liegt das Auge der Übernahme mehr als 20 m (0x6b6e20) vom Ziel, springt er trotzdem.
    void restart(std::optional<CameraHandover> handover = std::nullopt);

    // collision darf null sein (dann keine Wandprüfung). surface_of: Oberfläche unter dem Auto, siehe ChaseTarget.
    void update(const ChaseTarget& car, float dt, const TrackCollision* collision);

    const CameraView& view() const { return view_; }
    bool chase() const { return is_chase_pov(row_.pov); }
    float airborne_seconds() const { return now_ - grounded_stamp_; }
    const CubicPovTuning& tuning() const { return tuning_; }
    // Nachführer (für Tests).
    const CubicAxis& fov_axis() const { return fov_; }
    const CubicVec3& eye_local() const { return eye_; }
    const CubicVec3& target_local() const { return target_; }
    const CubicVec3& look_direction() const { return look_; }

private:
    struct Frame {
        Vec3 r0, r1, r2, origin;  // Zeilen wie D3D: vorn, quer, oben, Ursprung
    };
    CameraRow row_for(int pov) const;
    // 0x48b8c0 mit 0x48b530 und 0x48b7a0. Gibt den Kamerarahmen zurück.
    Frame set_desired(const CameraRow& row, const ChaseTarget& car, bool snap);
    void clip_against_world(const ChaseTarget& car, const TrackCollision& collision, Vec3& eye) const;

    std::array<CameraRow, 5> rows_{};
    int pov_ = kPovFar;
    CameraRow row_{};
    bool look_back_ = false;
    bool use_acceleration_ = true;
    bool pov_class_changed_ = false;  // mover+0x46
    bool restart_ = true;
    std::optional<CameraHandover> handover_;

    CubicAxis fov_;      // mover+0x30
    CubicVec3 eye_;      // mover+0x34, im Kamerarahmen
    CubicVec3 target_;   // mover+0x38, im Kamerarahmen
    CubicVec3 look_;     // mover+0x3c, Welt
    Vec3Average accel_;  // mover+0x50
    CubicPovTuning tuning_;

    float now_ = 0;             // Uhr 0x73ad34 in Sekunden
    float grounded_stamp_ = 0;  // mover+0x4c: letzter Zeitpunkt mit mehr als einem Rad am Boden
    CameraView view_;
};

}  // namespace nfsu
