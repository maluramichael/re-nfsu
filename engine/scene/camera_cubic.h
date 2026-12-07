#pragma once
// Bausteine des CubicCameraMover (Speed.exe, Typ 0x11, Standardkamera im Rennen):
//  - CubicAxis: kubischer Hermite-Nachführer einer Größe (0x30 Byte, Update 0x593d40, Ziel 0x4831c0).
//    Er ist die "Feder" der Kamera: jedes Bild legt er eine kubische Kurve vom aktuellen Wert und der
//    aktuellen Steigung zum Ziel mit Steigung 0 und geht dt / Dauer darauf weiter.
//  - CubicVec3: drei Achsen zu 0x90 Byte (CameraMoverBase_InitFields 0x42ad10, 0x4830f0).
//  - CubicPovTuning: Zeiten und Beschleunigungsfaktoren je Ansicht, tTable<CubicPovData> 0x705c70
//    (Daten 0x6fbf30.., Lookup 0x48ead0 bei 0.5, Mischung 0x48ad90).
//  - Vec3Average: gleitender Mittelwert über 4 Bilder (tAverage<bVector3> 0x48eb70 / Record 0x48ec00).
#include <array>

#include "core/math.h"

namespace nfsu {

class CubicAxis {
public:
    // Zustand +0x2c: 0 ruht, 1 läuft auf fester Kurve, 2 neues Ziel (Kurve wird neu gelegt).
    enum State : int16_t { Idle = 0, Running = 1, Retarget = 2 };

    float value = 0;                  // +0x0
    float rate = 0;                   // +0x4: Steigung je Kurvenparameter (nicht je Sekunde)
    float target = 0;                 // +0x8
    float target_rate = 0;            // +0xc
    float duration = 0;               // +0x24: Sekunden für die ganze Kurve
    float t_end = 10.0f;              // +0x28: 0x6b6e24 = 10.0, bricht die Kurve erst bei t >= 10 ab
    State state = Idle;               // +0x2c
    bool retarget_each_frame = true;  // +0x2e = 1 bei allen Achsen der Kamera (0x48b0a1, 0x48b0cd ...)

    // 0x4831c0: neues Ziel; nur wenn es vom aktuellen Wert abweicht, wird neu gelegt.
    void set_target(float v);
    // Ziel übernehmen (0x48b460 und Ende von 0x48b8c0): Wert = Ziel, Steigung = Zielsteigung, ruht.
    void snap();
    // 0x593d40(dt, 0, 0).
    void step(float dt);

    float t() const { return t_; }

private:
    float a_ = 0, b_ = 0, c_ = 0, d_ = 0;  // +0x10..+0x1c: x(t) = ((a t + b) t + c) t + d
    float t_ = 0;                          // +0x20
};

struct CubicVec3 {
    CubicAxis x, y, z;  // +0x0, +0x30, +0x60

    void set_target(Vec3 v) {
        x.set_target(v.x);
        y.set_target(v.y);
        z.set_target(v.z);
    }
    void set_duration(float d) { x.duration = y.duration = z.duration = d; }
    void set_duration(Vec3 d) {
        x.duration = d.x;
        y.duration = d.y;
        z.duration = d.z;
    }
    void snap() {
        x.snap();
        y.snap();
        z.snap();
    }
    void step(float dt) {
        x.step(dt);
        y.step(dt);
        z.step(dt);
    }
    Vec3 value() const { return {x.value, y.value, z.value}; }
    Vec3 target() const { return {x.target, y.target, z.target}; }
    Vec3 rate() const { return {x.rate, y.rate, z.rate}; }
    void set_value(Vec3 v, Vec3 r) {
        x.value = v.x, y.value = v.y, z.value = v.z;
        x.rate = r.x, y.rate = r.y, z.rate = r.z;
    }
};

// Eine Zeile CubicPovData (32 floats, 8 Vierergruppen) nach der Mischung 0x48ad90.
struct CubicPovTuning {
    float noise_gain = 0;    // v0.x: Faktor auf das Fahrbahnrauschen 0x441d80 (Winkel in 1/65536)
    float eye_time = 0;      // v0.y: Dauer der Augen-Achsen (mover+0x34)
    float target_time = 0;   // v0.z: Dauer der Ziel-Achsen (mover+0x38)
    float fov_time = 0;      // v0.w: Dauer des Sichtfelds (mover+0x30)
    Vec3 eye_accel_gain;     // v1: Beschleunigung im Kamerarahmen * v1 -> Versatz des Auges
    Vec3 eye_offset_min;     // v2: Klemmung des Versatzes (0x483430)
    Vec3 eye_offset_max;     // v3
    Vec3 target_accel_gain;  // v4: dasselbe für den Blickpunkt
    Vec3 target_offset_min;  // v5
    Vec3 target_offset_max;  // v6
    Vec3 look_time;          // v7: Dauer der Blickrichtungs-Achsen (mover+0x3c)
};

// Lookup in tTable<CubicPovData> 0x705c70 + pov*20 (Anzahl 2, Bereich 0..1, Skala 1) bei x = 0.5
// (0x6b6e28): Mittel der beiden Einträge. pov außerhalb 0..4 gibt Ansicht 0.
CubicPovTuning cubic_pov_tuning(int pov, float x = 0.5f);

// tAverage<bVector3> mit 4 Plätzen (0x48afd0: 0x48eb70 mit eax = 4).
class Vec3Average {
public:
    static constexpr int kSize = 4;
    void record(Vec3 v);  // 0x48ec00
    Vec3 average() const { return average_; }
    void clear() { *this = Vec3Average(); }

private:
    std::array<Vec3, kSize> ring_{};
    int filled_ = 0;  // +6
    int index_ = 0;   // +7
    Vec3 sum_;        // +0x10
    Vec3 average_;    // +0x20
};

}  // namespace nfsu
