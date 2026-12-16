#pragma once
// Hintergrundszene des Frontends: das Auto fährt durch einen Tunnel (Hauptmenü, Autowahl, Garage).
// Spezifikation nach dem Original (Szenenobjekt 0x746dd0, Init 0x4ada60, Straße 0x4ae530/0x4ae650, Tempo
// 0x4ae222..0x4ae381, Kamera SelectCarCameraMover 0x486c80/0x4870c0/0x487680), am Dekompilat des Caliko06-Klons
// (Commit 78f6fc3) gelesen; Einzelheiten in docs/frontend/hintergrundszene.md Abschnitt "Hintergrundszene".
//
// Stufe 1 des Nachbaus: Himmel, fünf Straßensegmente, Tempo mit Annäherung und Pendeln, Kamera aus dem
// Parametersatz. Noch nicht: nasse Straße (TRFE_ROAD02_Z, Spiegelung), Umgebungskarte (TRFE_ROAD02_Y), Flares
// der Deckenlampen, Ab- und Einfahrt beim Autowechsel.
#include <d3d9.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "core/math.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"

namespace nfsu {

// Parametersatz der Frontend-Kamera (SelectCarCameraMover +0x40, 16 floats, hier die benutzten).
struct FeCameraParams {
    float elevation = 93;         // P0, Grad, 85..140
    float yaw = 115;              // P1, Grad
    float distance = 6;           // P2
    float roll = 0;               // P3, Grad
    float fov = 45;               // P4, Grad, horizontal (Caliko06 flare_re.md §1/§2)
    Vec3 offset = {0, 0.75f, 0};  // P8..P10
    Vec3 target = {0, 0, 0.75f};  // P12..P14

    static FeCameraParams orbit();    // Standard der Autowahl/Garage (Konstruktor 0x486c80, .rdata 0x6b6cf4)
    static FeCameraParams preset0();  // Hauptmenü, "dramatisch" fest (Literale im Konstruktor 0x486c80)
    // Fester Satz aus den elf Werten einer Magazin-Pose (Modus 5, 0x487b20 aus 0x4b07b8..0x4b0808).
    static FeCameraParams pose(const std::array<float, 11>& v);
    static FeCameraParams blend(const FeCameraParams& a, const FeCameraParams& b, float s);  // Winkel kürzester Weg
};

// Auge der Kamera: eye = Rz(-P1) * Rx(-P0) * (-P8, -P9, -(P10 + P2)) (Matrixkette 0x487680; Deutung vermutet,
// Standard ergibt Augenhöhe 1,06 m bei 6,05 m Abstand). Blick auf das Ziel, um P3 gerollt.
Vec3 fe_camera_eye(const FeCameraParams& p);
Mat4 fe_camera_view(const FeCameraParams& p);
// Dauer eines Kameraübergangs: (|dP0| + |dP1| + 2 |dP4|) * 0,0055 s, mindestens 0,3 s (FUN_00487ee0).
float fe_camera_transition_seconds(const FeCameraParams& from, const FeCameraParams& to);

// Leerlauf-Orbit der Autowahl und Garage (Disassembly 0x4b0a48..0x4b0b79): Nach 30 s ohne Eingabe dreht die Kamera um
// das Auto, Gier 9 Grad/s (0,15 * 60), dazu die Elevation mit 29 s Periode, höchstens 1,5 Grad/s (0,05 * 60 *
// clamp(sin, -0,5, 0,5)), begrenzt auf 85..140 Grad. Jede Eingabe, jeder Moduswechsel und jeder Autowechsel setzt
// zurück. Rein, ohne Gerät testbar. Beginn der Sinuskurve bei Leerlaufbeginn (vermutet: das Original nimmt die
// Gesamtzeit), damit die Kamera ohne Sprung anläuft.
struct FeIdleOrbit {
    static constexpr float kThreshold = 30.0f;  // 0x6b6b00; 120 s mit gesetztem Merker [S14 0x735e7c], nicht nachgebaut
    float idle = 0;                             // s seit der letzten Eingabe
    float yaw = 0;                              // aufgelaufene Drehung in Grad (auf die Basis der Kamera addieren)
    float elevation = 0;                        // aufgelaufene Neigung in Grad
    bool active() const { return idle >= kThreshold; }
    void reset() { *this = FeIdleOrbit(); }
    // base: Kamera ohne Orbit (für die Grenzen der Elevation).
    void update(float dt, const FeCameraParams& base);
};

// Tempo der Szene (km/h): nähert sich dem Ziel mit 10 km/h je Sekunde, dazu Pendeln aus zwei Sinuskurven,
// ab 20 km/h voll, unter 5 km/h aus. Rein, ohne Gerät testbar.
struct FeRoadMotion {
    float speed_kmh = 0;  // geglättetes Grundtempo
    float position = 0;   // Straßenweg in m, mod 200
    float distance = 0;   // gesamter Weg (Räder)
    float time = 0;
    void update(float dt, float target_kmh);
    float shown_kmh() const;  // mit Pendeln
};

class FrontEndScene {
public:
    // Solids aus FrontEnd/FrontB.lzc, Texturen aus FrontEnd/Road_Segment.bin, fehlende aus Global/GLOBALB.BUN.
    // Wirft, wenn die Dateien fehlen.
    FrontEndScene(IDirect3DDevice9* device, const std::string& data_dir);

    // Texturen und Zeichenzustände der Szene (für Prüfungen).
    const TextureCache& textures() const { return textures_; }
    const MaterialTable& materials() const { return materials_; }
    // Alle Texturen, die die gezeichneten Solids verlangen.
    const std::vector<uint32_t>& used_textures() const { return used_textures_; }

    FeRoadMotion& motion() { return motion_; }
    const FeRoadMotion& motion() const { return motion_; }
    // Himmel und Straße mit gesetzter Ansicht und Projektion (vor dem Auto zeichnen).
    void draw(IDirect3DDevice9* device, const Mat4& view, const Mat4& projection) const;

private:
    // Was Road_Segment.bin nicht hat: aus GLOBALB.BUN, sonst durchsichtig (siehe .cpp).
    void add_shared_textures(const std::string& data_dir);

    TextureCache textures_;
    MaterialTable materials_;
    std::vector<uint32_t> used_textures_;
    std::vector<std::unique_ptr<Model>> segment_;  // TRFE_ROAD02_A, _02_A .. _09_A
    std::unique_ptr<Model> sky_;
    FeRoadMotion motion_;
};

}  // namespace nfsu
