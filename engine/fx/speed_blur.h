#pragma once
// Geschwindigkeitsunschärfe wie SpeedBlurPass 0x40cd40 (Speed.exe), ohne D3D: hier steht nur die Rechnung, die
// Durchgänge selbst macht fx/post_process. Quelle: Ghidra-Dekompilat und Disassemblat von 0x40cd40 (Caliko06
// census/ghidra/decomp_0x401000_0x4a6800.c, docs/re/blur.md); alle Konstanten aus .data, gelesen im Speicherabbild,
// jede wird nur von 0x40cd40 gelesen (blur.md, Gegenprobe per Ghidra-Querverweis).
//
// Ablauf je Bild (0x40cd40):
//   1. n (Sonderkamera-Rampe, [0x73641c]) läuft auf die Marke "Sonderkamera aktiv" ([0x73654c]) zu:
//      +0.2 je Bild hoch, -0.1 runter, nur wenn |n - Marke| > 1/255.
//   2. v = Geschwindigkeit des Kamera-Auges (Kameraobjekt +0x1e0, geschrieben von Camera::SetCameraMatrix
//      0x47d070 als (Position - vorige Position) / dt). Tempo = |v| in m/s.
//   3. v wird mit der Kameramatrix (Welt -> Ansicht, w = 0) gedreht und normiert -> (a, b, c); unter 1e-5 m/s
//      bleibt der Vektor 0.
//   4. Grundwert = 0 bis 25 m/s, 1 ab 125 m/s, dazwischen linear. t = Grundwert + 1.1 * n, höchstens 0.65.
//   5. t < 1/255: keine Unschärfe.
//   6. s = t * 0.00625 * (1 + 0.5 n) * 1.2; Verschiebungen je Abgriff v0..v3 = (a + c, b + c, a - c, b - c) * s,
//      im zweiten Streifendurchgang mal 4.
//   7. Deckkraft w = min(1.5 t, 1), als Byte w * 255 (abgeschnitten wie _ftol 0x674898) in D3DRS_BLENDFACTOR.
#include <array>
#include <cstdint>

#include "core/math.h"

namespace nfsu::fx {

// Konstanten aus dem Abbild (Adresse = Ort in .data).
namespace speed_blur_const {
constexpr float kSpeedStart = 25.0f;           // 0x702a38
constexpr float kSpeedFull = 125.0f;           // 0x702a3c
constexpr float kMaxStrength = 0.65f;          // 0x702a40
constexpr float kStreakPerTap = 0.00625f;      // 0x702a44
constexpr float kRampUp = 0.2f;                // 0x702a48
constexpr float kRampDown = 0.1f;              // 0x702a4c
constexpr double kSpecialWeight = 1.1;         // 0x6cccf8 (double)
constexpr float kMinStrength = 1.0f / 255.0f;  // 0x6cc970
constexpr double kRampEpsilon = 1.0 / 255.0;   // 0x6ccd00 (double)
constexpr float kMinSpeed = 1e-5f;             // 0x6ccb7c
constexpr float kSpecialStreak = 0.5f;         // 0x6cc7dc
constexpr float kStreakScale = 1.2f;           // 0x6ccc64
constexpr double kSecondPass = 4.0;            // 0x6cc9d8 (double)
constexpr float kBlendScale = 1.5f;            // 0x6ccc0c
// Own stabilisation, not in the original: suppress per-frame camera/eye jitter in the streak.
constexpr float kSmoothingTime = 0.12f;  // seconds; exponential filter time constant
constexpr float kMaxFrameAlpha = 0.35f;  // cap at very low frame rates / hitches
}  // namespace speed_blur_const

// Was die Durchgänge eines Bildes brauchen.
struct SpeedBlurFrame {
    bool active = false;           // t >= 1/255
    float speed = 0;               // |v| des Auges, m/s
    float strength = 0;            // t
    float special = 0;             // n nach diesem Bild
    std::array<float, 4> pass1{};  // v0..v3 * s, erster Streifendurchgang (0x40d090)
    std::array<float, 4> pass2{};  // dasselbe mal 4.0, zweiter Durchgang
    uint8_t blend = 0;             // D3DRS_BLENDFACTOR-Byte (in alle vier Kanäle)
};

// Reine Rechnung von 0x40cd40 für gegebene Größen: view_velocity = v nach Schritt 3 vor dem Normieren,
// speed = |v| vor der Drehung (die Drehung ändert die Länge nicht), special = n nach Schritt 1.
SpeedBlurFrame evaluate_speed_blur(Vec3 view_velocity, float speed, float special);

// Moves the point the streaks run towards from the middle of the picture up by this share of half its height. Own rule
// for split screen, whose projection moves the horizon by as much.
void move_blur_centre(SpeedBlurFrame& frame, float up);

// Schritt 1: n eine Stufe auf die Marke zu.
float step_special_ramp(float n, bool special_camera);

// Zustand über die Bilder: vorige Augenposition (Camera +0xd0.. in 0x47d070) und n.
class SpeedBlur {
public:
    // Nach einem Kameraschnitt: 0x47d070 kopiert dann die aktuelle Matrix in die vorige (Geschwindigkeit 0).
    void cut() {
        fresh_ = true;
        have_velocity_ = false;
        smoothed_velocity_ = {};
    }

    // view: Welt -> Ansicht wie für das Zeichnen (D3D-Zeilenvektoren). dt: Bildzeit in s.
    // special_camera: Sprungkamera, Zeitlupe, Zonenvorschau ([0x73654c]); im Rennen ohne diese Kameras false.
    SpeedBlurFrame update(Vec3 eye, const Mat4& view, float dt, bool special_camera = false);

    float special() const { return special_; }

private:
    bool fresh_ = true;
    bool have_velocity_ = false;
    Vec3 previous_eye_;
    Vec3 smoothed_velocity_;  // filtered view-space eye velocity for a stable streak
    float special_ = 0;
};

}  // namespace nfsu::fx
