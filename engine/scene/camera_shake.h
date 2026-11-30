#pragma once
// Kamerastöße.
//
// 1. ImpactShake: der Stoß der Rennkamera bei harten Schlägen. Belegt im Dekompilat:
//    - Auslöser MaybeCameraShake 0x575200, je Bild für jedes Auto aufgerufen (0x420fd2) mit der
//      Beschleunigung car+0x80 = (v - v_vorher) / dt (0x426930). Gewichtet (0.7, 0.5, 2.0) (0x704520..28);
//      ab 250 (0x6b5cb0) bis 600 (0x6b5cb4) wird ein Stoß mit Stärke 0.08..0.16 (0x6b5cb8/bc) und
//      Dauer 0.3..0.7 s (0x6b5cc0/c4) angelegt, Frequenz 17 (0x6b5c44), aber nur, wenn er stärker ist als
//      der noch laufende. In der Landeansicht des Sprungs (ctrl+0x60 == 7): Stärke * 0.8, Dauer * 1.2.
//      Kein Stoß, wenn die Fahrerkamera (Typ 1 oder 0x11) in Ansicht 3 steht (ctrl+0x24 == 3).
//    - Ablauf 0x574eb0: Zeit += dt / Dauer, Ende außerhalb der Hüllkurve 0x704570 -> 0x6f1390
//      (0,1) (0.1,0.7) (0.3,0.5) (0.5,0.4) (1,0).
//    - Anwendung ApplyCameraShake 0x575040 (aus CubicCameraMover::Update 0x48c17c): nur bei Zeitfaktor >= 1
//      (RaceManager+0x2e0, SlowMoStart 0x420050). k = ftol(Frequenz * Zeit); bei ungeradem k ist der Ausschlag 0,
//      sonst Hüllkurve(Zeit). Richtung = -(Beschleunigung, auf Stärke skaliert) * Ausschlag, in den
//      Ansichtsraum gedreht; Drehung um x mit -1200 * (y + z), um y mit 2000 * x (0x704510/14, 1/65536),
//      um z mit 0 (0x704518) und danach von rechts an die Ansichtsmatrix multipliziert.
//
// 2. CameraShakePresets (Chunk 0x34492 in Global/INGAMEB.BUN, "ShakeA1".."ShakeC2"): 9 Datensätze zu 0x230
//    Byte, geladen von CameraTables_LoadChunk 0x47dcd0 nach CameraLoader+0x9fc/0xa00. Gelesen werden sie nur
//    von CameraLoader::FindRandomCameraShake 0x47e080, und das hat einen einzigen Aufrufer:
//    DemoCameraCoordinator 0x47e300 (Vorführ- und Wiederholungskameras). Die Rennkamera nutzt sie nicht.
#include <string>
#include <vector>

#include "core/math.h"

namespace nfsu {

class ChunkFile;

class ImpactShake {
public:
    // 0x575200 mit der Beschleunigung des Autos (Welt, m/s²). landing_view: Sprungkamera Modus 7 läuft.
    // pov3_drive_camera: Fahrerkamera in Ansicht 3 (dann kein Stoß).
    void on_acceleration(Vec3 acceleration, bool landing_view, bool pov3_drive_camera);
    // 0x574eb0 (je Bild, Spielzeit).
    void update(float dt);
    // 0x575040: dreht die Ansicht. time_scale < 1 (Zeitlupe) lässt sie unverändert.
    Mat4 apply(const Mat4& view, float time_scale) const;

    bool active() const { return active_; }
    float time() const { return time_; }
    float duration() const { return duration_; }
    float strength() const { return strength_; }
    // Ausschlag 0..1 zum jetzigen Zeitpunkt (0 bei ungeradem Takt oder ohne Stoß).
    float envelope() const;
    // Drehwinkel (1/65536) um x und y, die apply gerade verwenden würde, für Tests und Bilder.
    void angles(const Mat4& view, int& pitch, int& yaw) const;

private:
    bool active_ = false;   // Zeiger auf die Hüllkurve gesetzt (0x73b230)
    Vec3 direction_;        // +0x0..+0x8: -Beschleunigung, auf Stärke skaliert
    float time_ = 0;        // +0x14
    float duration_ = 1;    // +0x18
    float frequency_ = 17;  // +0x1c
    float strength_ = 0;
};

// Ein Datensatz aus 0x34492.
struct CameraShakePreset {
    std::string name;   // +0x0, 32 Byte
    int kind = 0;       // +0x20: Schlüssel für FindRandomCameraShake (1 = A, 2 = B, 3 = C)
    float rate = 0;     // +0x24: 3.0, 4.0, 5.0; Bedeutung vermutet (Abtastrate je Sekunde)
    struct Sample {
        float x = 0, y = 0;  // +0x30 + i*16: zwei floats, danach zwei Nullen
    };
    std::vector<Sample> samples;  // +0x28: Anzahl (höchstens 32)
};

// Liest alle Datensätze aus einer Chunk-Datei (Global/INGAMEB.BUN). Leer, wenn der Chunk fehlt.
std::vector<CameraShakePreset> load_camera_shake_presets(const ChunkFile& file);

}  // namespace nfsu
