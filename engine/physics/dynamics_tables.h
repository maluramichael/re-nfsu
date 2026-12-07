#pragma once
// Tabellen und Nachschlagefunktionen der Fahrphysik, Werte aus dem Abbild von Speed.exe 1.4
// (Speicherabbild der eigenen Installation, Datei-Offset = Adresse - 0x400000). Jede Tabelle mit Kopf- und
// Datenadresse.
#include <cmath>

namespace nfsu::dyn {

// UniformTable::Lookup 0x583ea0: Kopf {n, x0, x1, 1/Schritt, Daten}. i = ganzzahlig((x - x0) / Schritt),
// i < 0 gibt den ersten, i >= n - 1 den letzten Wert, sonst linear zwischen i und i + 1.
// Vermutet: _ftol_nocw schneidet ab (der Bruchteil wird mit Float_Truncate 0x4387e0 gebildet).
struct UniformTable {
    int n;
    float x0, x1;
    const float* data;

    float operator()(float x) const {
        const float t = (x - x0) * (static_cast<float>(n - 1) / (x1 - x0));
        if (!(t > -1.0e9f && t < 1.0e9f)) return t > 0 ? data[n - 1] : data[0];
        const int i = static_cast<int>(t);  // schneidet zur Null hin ab wie _ftol
        if (i < 0) return data[0];
        if (i >= n - 1) return data[n - 1];
        const float f = t - std::floor(t);
        return f * data[i + 1] + (1.0f - f) * data[i];
    }
};

// PairTable::Lookup 0x454f30 (und LinearTable::Lookup 0x583f20): Punkte (x, y), stückweise linear,
// außerhalb flach.
struct PairTable {
    int n;
    const float (*pts)[2];

    float operator()(float x) const {
        if (n < 2 || x <= pts[0][0]) return pts[0][1];
        if (x >= pts[n - 1][0]) return pts[n - 1][1];
        for (int i = 0; i + 1 < n; ++i) {
            if (x >= pts[i][0] && x < pts[i + 1][0]) {
                const float f = (x - pts[i][0]) / (pts[i + 1][0] - pts[i][0]);
                return f * pts[i + 1][1] + (1.0f - f) * pts[i][1];
            }
        }
        return pts[n - 1][1];
    }
};

// RigidBody::GetDerivative 0x585410: Drehdämpfung über |omega|, Kopf 0x704478, Daten 0x6f08c8.
inline constexpr float kSpinDampData[6] = {0.05f, 0.05f, 0.25f, 0.7f, 2.0f, 5.0f};
inline constexpr UniformTable kSpinDamp{6, 0.0f, 10.0f, kSpinDampData};
// Ruhemaß über max(|v| / 4, |omega| / 2), Kopf 0x70448c, Daten 0x6f08e0.
inline constexpr float kRestData[8] = {1.5f, 1.0f, 0.6f, 0.22f, 0.06f, 0.03f, 0.015f, 0.0f};
inline constexpr UniformTable kRest{8, 0.0f, 1.0f, kRestData};

// Wheel::LateralForceCurve 0x587740: 7 Tabellen (Zeiger 0x6f084c, Daten ab 0x6f07bc) über 0.8 * Last / tire[+4].
inline constexpr float kLateralData[7][6] = {
    {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f},   {0.0f, 1.2f, 2.3f, 3.0f, 3.0f, 2.8f},
    {0.0f, 1.7f, 3.2f, 4.3f, 5.1f, 5.2f},   {0.0f, 1.8f, 3.5f, 4.9f, 5.8f, 6.1f},
    {0.0f, 1.83f, 3.6f, 5.0f, 5.96f, 6.4f}, {0.0f, 1.86f, 3.7f, 5.1f, 6.13f, 6.7f},
    {0.0f, 1.9f, 3.8f, 5.2f, 6.3f, 7.1f},
};
inline constexpr UniformTable kLateral[7] = {
    {6, 0, 10, kLateralData[0]}, {6, 0, 10, kLateralData[1]}, {6, 0, 10, kLateralData[2]}, {6, 0, 10, kLateralData[3]},
    {6, 0, 10, kLateralData[4]}, {6, 0, 10, kLateralData[5]}, {6, 0, 10, kLateralData[6]},
};

// Car::UpdateSpeed 0x4791f0: Drehdämpfung in der Luft über |omega|, Tabelle 0x705e14 (Punkte 0x705dfc).
inline constexpr float kAirSpinPts[3][2] = {{0.0f, 0.0f}, {0.4f, 0.0f}, {2.0f, 20.0f}};
inline constexpr PairTable kAirSpin{3, kAirSpinPts};

// DriveTrain 0x46e440: Motorbremse im Schub, Tabelle 0x705ea0.
inline constexpr float kIdleBrakePts[5][2] = {
    {-10.0f, 1.0f}, {-7.5f, 0.96f}, {-3.5f, 0.925f}, {-0.3f, 0.875f}, {-0.05f, 0.0f}};
inline constexpr PairTable kIdleBrake{5, kIdleBrakePts};

// Zeilen der Antriebsarttabelle 0x6f0fc0 (0x6c Byte = 27 floats, Zeile nach phys+0x1c0: < 0.2 Front,
// <= 0.8 Allrad, sonst Heck). DriveTrain+0x1c zeigt auf die Zeile (0x46d390 liest [+0x5c], [+0x60], [+0x68]).
inline constexpr float kDriveRows[3][27] = {
    {-14,   -11,  -7,    0.55f, 0.55f,  0,     0.2f, 0.3f,  0.5f, 0, 0.05f, 0.1f,  0.15f, 1,
     0.95f, 0.9f, 0.85f, 0.35f, 0.175f, 0.55f, 0.7f, 0.85f, 1,    1, 0,     -0.7f, -0.9f},
    {-9,    -7.5f, -5,    0.55f, 0.5f, 0, 0.2f, 0.3f, 0.5f, 0,    0.05f, 0.1f,  0.15f, 1,
     0.95f, 0.9f,  0.85f, 0.35f, 0.5f, 5, 4.6f, 4.3f, 4,    1.2f, 0,     -0.7f, -0.9f},
    {-10,   -9,   -8,    0.55f, 0.6f,   0,    0.15f, 0.2f, 0.3f, 0,    0.05f, 0.1f,  0.15f, 1,
     0.95f, 0.9f, 0.85f, 0.35f, 0.825f, 1.3f, 1.35f, 1.4f, 1.4f, 1.1f, 0,     -0.7f, -0.9f},
};

// Nitro-Moment in kN*m je Einheit Nitrostärke (phys+0x2ac): Engine::Engine 0x46c7c0 legt Engine+0x60 mit 9 Punkten
// von Leerlauf bis Schaltdrehzahl (phys Motor +0x0, +0x4) über die Daten 0x6fff34 an (0x46c842..0x46c867),
// 0x46cff0 liest sie mit lea esi,[edi+0x60] (0x46d06c) statt der Drehmomentkurve.
inline constexpr float kNitroTorqueData[9] = {0.3f, 0.4f, 0.45f, 0.5f, 0.55f, 0.6f, 0.7f, 1.0f, 0.7f};

// Begrenzer-Unterbrechung je Gang (Index wie DriveTrain+0x3c: R, N, 1..6), 0x700004.
inline constexpr float kLimiterCut[8] = {0.05f, 0.04f, 0.055f, 0.06f, 0.07f, 0.075f, 0.075f, 0.075f};

// Lenkung (Driver 0x460a80, 0x460de0), Geschwindigkeit in m/s (car+0x3d0 = CarState+0x390).
inline constexpr float kSteerMaxData[10] = {45, 23, 11, 5.5f, 4, 3.1f, 2.9f, 2.9f, 2.9f, 2.9f};  // 0x705f48 -> 0x700178
inline constexpr float kSteerSpeedData[10] = {1,     0.92f, 0.78f, 0.64f, 0.54f,
                                              0.48f, 0.42f, 0.38f, 0.34f, 0.32f};  // 0x705f84 -> 0x700150
inline constexpr float kSteerInputData[6] = {1, 1.1f, 1.2f, 1.25f, 1.35f, 1.45f};  // 0x705f70 -> 0x700220
// Gegenlenken 0x460a80: Driftmodus (0x4607a0) Tabelle 0x705f34, sonst 0x705f20.
inline constexpr float kCounterSteerData[5] = {0.525f, 0.55f, 0.575f, 0.6f, 1};         // 0x705f34 -> 0x7001dc
inline constexpr float kCounterSteerStreetData[5] = {0.65f, 0.7f, 0.74f, 0.77f, 0.9f};  // 0x705f20 -> 0x7001c8
inline constexpr float kSteerRateData[6] = {1, 1.1f, 2.2f, 3.1f, 3.7f, 4.5f};           // 0x705f98 -> 0x7001f0
inline constexpr float kSteerRateInputData[6] = {1, 1.1f, 1.25f, 1.4f, 1.5f, 1.65f};    // 0x705fac -> 0x700208
inline constexpr UniformTable kSteerMax{10, 0, 160, kSteerMaxData};
inline constexpr UniformTable kSteerSpeed{10, 0, 160, kSteerSpeedData};
inline constexpr UniformTable kSteerInput{6, 0, 1, kSteerInputData};
inline constexpr UniformTable kCounterSteer{5, 0, 1, kCounterSteerData};
inline constexpr UniformTable kCounterSteerStreet{5, 0, 1, kCounterSteerStreetData};

// Drift-Gierdämpfung 0x479350: Anteil über |Schräglauf| in rad (Paartabelle, in der eigenen Exe 0x779aa4 mit
// Punkten ab 0x779b60, gebaut zur Laufzeit), ab 90 Grad 0.
inline constexpr float kDriftYawPts[5][2] = {
    {0, 0}, {0.785398f, 0.7f}, {1.308997f, 0.9f}, {1.553343f, 1}, {1.570796f, 0}};
inline constexpr PairTable kDriftYaw{5, kDriftYawPts};
// Gleitfaktor der Hinterräder (wheel+0x180) über 0.55 |Gierrate| + 0.45 |Schräglauf|, Tabelle 0x705e1c -> 0x6ffe6c.
inline constexpr float kDriftSlideData[10] = {1.1f, 0.93f, 0.86f, 0.82f, 0.8f, 0.792f, 0.78f, 0.77f, 0.765f, 0.76f};
inline constexpr UniformTable kDriftSlide{10, 0, 1, kDriftSlideData};
inline constexpr UniformTable kSteerRate{6, 0, 10, kSteerRateData};
inline constexpr UniformTable kSteerRateInput{6, 0, 1, kSteerRateInputData};

}  // namespace nfsu::dyn
