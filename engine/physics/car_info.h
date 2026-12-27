#pragma once
// Fahrzeugdaten aus GLOBALB.BUN, Chunk 0x34600 (CarTypeInfo).
// Quelle: Caliko06 docs/re/tuning.md Abschnitt 1, tools/re/carinfo.py (35 Datensätze zu 0xc90 Byte,
// Lader 0x57c8b0, Physikblock CarPhysicsInfo ab Datensatz+0x110). Feldbedeutungen je Feld unten mit Beleg.
// Offsets "phys+X" sind relativ zu Datensatz+0x110, so wie Caliko06 sie schreibt.
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/math.h"
#include "physics/convex_hull.h"

namespace nfsu {

class ChunkFile;

// Ein Rad (phys+0x10 + i*0x30). Reihenfolge in den Daten: (+x,+y), (+x,-y), (-x,-y), (-x,+y);
// bei x vorn und y links also VL, VR, HR, HL. Klassifizieren immer über das Vorzeichen, nie über den Index.
struct CarWheelInfo {
    Vec3 position;     // +0x0..+0x8, Radmitte relativ zum Schwerpunkt, z = Fahrhöhe (tuning.md: Fahrwerk senkt
                       // +0x18/0x48/...)
    float radius = 0;  // +0x10, 0.3157 beim RX7; physics.md: wheel+0x14 -> +0x10 ist der Radius in 0x587330
    float width = 0;   // +0x14, vermutet (0.225)
};

// Reifenblock (phys+0xd0 vorn, phys+0xf0 hinten, je 8 floats; tuning.md "tires").
struct TireInfo {
    float peak_slip_deg =
        12;  // +0x0: Schräglaufwinkel in Grad, bei dem Tabelle 6 erreicht ist (0x587740: slip*57.3/[+0]*6)
    float load_scale = 1;        // +0x4: Teiler der Last vor dem Tabellenzugriff (0x587740: 0.8*load/[+4])
    float lateral_scale = 1;     // +0x8: Faktor auf die Seitenkraft (0x587740: *[+8]*2.5)
    float static_friction = 1;   // +0xc: Haftgrenze (0x587830, physics.md "static limit")
    float sliding_friction = 1;  // +0x10: Gleitgrenze (0x587330, physics.md "sliding limit")
};

// Motor (phys+0x1f0, an den Konstruktor 0x46c7c0 übergeben).
struct EngineInfo {
    float idle_rpm = 0;     // +0x0
    float redline_rpm = 0;  // +0x4: Schaltdrehzahl-Suche endet hier (0x46d1c0, accel.md "Shift")
    float max_rpm = 0;      // +0x8: Ende der Drehmomentkurve, Drehzahlbegrenzer (0x46ca90)
    float inertia = 0;      // +0xc: vermutet Trägheit des Motors in t*m² (0.0002)
    // +0x10: 9 Stützstellen idle..max in kN*m (0x46c7c0 legt Tabelle 9 Punkte von [0] bis [2] an).
    std::array<float, 9> torque{};
    // +0x34: Turbokurve, gleiche Stützstellen. 0x575bc0 addiert sie bei jedem Aufbau zur Drehmomentkurve.
    std::array<float, 9> turbo{};
    // +0x58: 3 Stützstellen idle..max: Motorbremsmoment. 0x46cff0 liest es über lea esi,[edi+0x38] (Bytes bei
    // 0x46d139, Tabelle aus dem Konstruktor 0x46c7c0 mit param+0x58) und zieht (1 - Gas) * Kurve ab.
    std::array<float, 3> engine_brake{};
};

// Getriebe (phys+0x1b0, DriveTrain-Info, Zeilen der Getriebe-Upgrades ersetzen 0x40 Byte ab hier).
struct TransmissionInfo {
    float launch_fraction = 0;  // +0x0: 0x46d1c0 setzt Eintrag 1 = idle + [+0]*(redline-idle); vermutet Anfahrdrehzahl
    float final_drive_front = 0;  // +0x8 (accel.md: fd = split*[0x1bc] + (1-split)*[0x1b8])
    float final_drive_rear = 0;   // +0xc
    float rear_drive_split = 0;   // +0x10: 0 Front, 0.5 Allrad, 1 Heck (physics.md phys+0x1c0)
    int gear_count = 0;           // +0x18: Zahl der Vorwärtsgänge (int, 0x46d1c0)
    float clutch_stiffness = 0;   // +0x14: Kupplungsmoment je rad/s Drehzahldifferenz (0x46e270, 0x46e440)
    float clutch_rate = 0;        // +0x1c: Kupplungsrate (DriveTrain::GetDerivative 0x46dfa0, info+0x1c)
    // +0x20: Übersetzungen, Index 0 = Rückwärts, 1 = Leerlauf, 2.. = Gänge (0x46d9f0: info+0x20+gear*4).
    std::array<float, 8> ratios{};
};

// Federbein (phys+0x170 vorn, phys+0x190 hinten, je 8 floats; Suspension::Update 0x588580 liest sie über
// Suspension+0x14, der Konstruktor 0x476840 wählt phys+0x170 + (Rad/2)*0x20).
struct SuspensionInfo {
    float progressive = 0;  // +0x0: Kraft = (max(x,0)*[+0] + 1) * [+4] * x
    float spring = 0;       // +0x4: Federrate kN/m
    float bump = 0;         // +0x8: Dämpfer beim Einfedern (v > 0)
    float rebound = 0;      // +0xc: Dämpfer beim Ausfedern (v <= 0)
    float anti_roll = 0;    // +0x10: Stabilisator, wirkt auf x - x(Partnerrad)
    float max_travel = 0;   // +0x14: größte Einfederung (Anschlag oben)
    float min_travel = 0;   // +0x18: kleinste Einfederung (negativ, Rad hängt aus)
};

// Bremsen (phys+0x270; Radzeiger +0x1c zeigt hierher, 0x587330 liest +4 und +8).
struct BrakeInfo {
    float brake_torque = 0;      // +0x4: Bremsmoment je Rad = [+4] * 4 * Radbremseingang (0x587330, 0x6f0784 = 4)
    float handbrake_torque = 0;  // +0x8: Handbremse = [+8] * 10 * Eingang (0x6f0788 = 10)
    float front_share = 0.5f;    // +0xc: Eingang hinten 2*[+0xc]*Bremse, vorn 2*(1-[+0xc]) (0x47792a..0x47794b)
};

// Kamerazeile (Datensatz+0xb60, 5 Zeilen zu 16 Byte; camera.md Abschnitt 4).
struct CameraRow {
    int16_t pov = 0;     // 0 fern, 1 nah, 2 Haube, 3 Stoßstange, 4 hoch (Namen vermutet)
    int16_t aux = 0;     // Neigungswort, 65536 = 360 Grad (vermutet)
    float distance = 0;  // negativ = hinter dem Auto
    float height = 0;
    float lateral = 0;
};

struct CarInfo {
    std::string name;      // Datensatz+0x0
    std::string geometry;  // Datensatz+0x40, z.B. CARS\RX7\GEOMETRY.BIN
    bool tuner = false;    // Datensatz+0xc54 == 0 (20 Tuner, 15 Verkehrsautos mit 2; tuning.md Abschnitt 1)
    // Datensatz+0xd8 (char): PhysicsMover 0x476840 schreibt ihn nach Engine+0x74 (0x476c26..0x476c30), 0x46cff0
    // multipliziert das Motormoment nur dann mit 1.05 (0x700024). Bei allen 35 Autos 0, in GLOBALB.BUN wie im
    // Speicherabbild; einen anderen Schreiber von Engine+0x74 gibt es nicht.
    bool torque_boost = false;

    Vec3 cg_offset;  // phys+0x0..0x8: Schwerpunkt relativ zum Modellursprung (0x477100 -> body+0x1d0, Schalter 0x6ffde4
                     // = 1)
    std::array<CarWheelInfo, 4> wheels{};
    TireInfo front_tire, rear_tire;
    float mass = 0;   // phys+0x110 in t (tuning.md, accel.md)
    Vec3 dimensions;  // phys+0x114..0x11c Länge, Breite, Höhe (0x576250: Trägheit als Quader)
    Vec3 inertia;     // phys+0x120, +0x134, +0x148: Diagonale der Trägheitsmatrix in t*m² (m/12*(b²+c²) passt)
    std::array<float, 16>
        inertia_matrix{};          // phys+0x120: ganze 4x4-Matrix (RigidBody::SetMassInertia 0x584b10 invertiert sie)
    float ground_yaw_inertia = 1;  // phys+0x160: Faktor auf Izz für die zweite Inverse body+0x190 (0x584b10)
    std::array<SuspensionInfo, 2> suspension{};  // phys+0x170 vorn, phys+0x190 hinten
    TransmissionInfo transmission;
    EngineInfo engine;
    float drag = 0;  // phys+0x260: k in k*v² (accel.md §1.4), applied by 0x462f90 (Vehicle::aero_forces)
    std::array<float, 3>
        aero{};  // phys+0x264 front, +0x268 rear: downforce per m/s (0x462f90); times +0x26c on the preload (0x477100)
    float steering_ratio = 1;  // phys+0x270: Faktor auf den Lenkwinkel (Driver::SteerUpdate 0x460970, 1.15 beim RX7)
    BrakeInfo brakes;
    float rear_assist_base = 0;  // phys+0x280 (0.0 bei allen Autos)
    float rear_assist_gain = 0;  // phys+0x284 (2.5 bei allen Autos)
    float yaw_limit = 0;         // phys+0x288: Begrenzung des Giermoments body+0x1e0 (17.0, 0x585410)
    float yaw_limit_alt = 0;     // phys+0x28c: dasselbe bei CarState+0x3c0 == 1 (0x4774a0)
    float top_speed_limit = 0;   // phys+0x290: body+0x1e4, 0 bei allen Serienautos (0x585410 rechnet dann nichts)
    // Nitro (phys+0x2a0..+0x2ac, Pfad 4 kopiert die Zeile, tuning.md Abschnitt 1): Serie 0 s, 0 Schüsse.
    float nitrous_seconds = 0;   // +0x2a0
    int nitrous_shots = 0;       // +0x2a4
    float nitrous_strength = 0;  // +0x2ac: Faktor auf die Nitrotabelle 0x6fff34, solange Nitro brennt (0x46cff0)

    // Collision hull from the car's GEOMETRY.BIN in model coordinates (load_car_hull); without it a box of
    // `dimensions`.
    std::shared_ptr<const ConvexHull> hull;

    std::vector<uint8_t> record;  // ganzer Datensatz (0xc90 Byte) für die Tuning-Tabellen

    std::array<CameraRow, 5> camera_rows{};      // Datensatz+0xb60 (Satz 1)
    std::array<CameraRow, 5> camera_rows_alt{};  // Datensatz+0xbb0 (Satz 2, wenn [0x7364a0] == 3)

    // Drehmomentkurve wie zur Laufzeit: Grundkurve + Turbokurve (0x575bc0).
    std::array<float, 9> effective_torque() const;
    const CameraRow* camera_row(int pov) const;
};

// PhysicsUpgradeSpecification (RideInfo+8): Stufe 0..3 je Leistungspfad und Junkman-Teil je Pfad.
// Pfade: 0 Gewicht, 1 Fahrwerk, 2 Motor, 3 Turbo, 4 Nitro, 5 ECU, 6 Getriebe, 7 Reifen, 8 Bremsen, 9 Spoiler,
// 10 Bodeneffekt (tuning.md Abschnitt 1).
struct UpgradeSpec {
    std::array<int, 11> level{};
    std::array<bool, 11> junkman{};
    static UpgradeSpec all(int level) {
        UpgradeSpec s;
        s.level.fill(level);
        return s;
    }
};

// Rennart für die Fahrphysik: Drag [0x78a344], Drift [0x78a345] (in der eigenen Exe 0x78a334/0x78a335), sonst
// Straßenrennen (Rundkurs, Sprint, Knockout, freie Fahrt).
enum class DriveMode : uint8_t { Street, Drag, Drift };

// RideInfo::RebuildPhysicsInfo 0x57f2b0 bis vor die Beschleunigungstabelle:
// 1. CompleatCarPhysicsInfo::BuildCarPhysicsInfo 0x575960 mit 0x575a10, 0x575a90, 0x575b30, 0x575bc0, 0x576360
//    und BuildBodyInfo 0x576250: Serienblock kopieren, je Pfad die Zeile der Stufe ersetzen oder addieren, Masse
//    und Trägheit neu.
// 2. Nur im Driftrennen: die Zeile der Antriebsart (0x473fc0 über +0x1c0) zieht Masse, Bodenträgheit und
//    Reifengriff anteilig zur Serie zurück und rastet die Antriebsaufteilung +0x1c0 ein (auch beim Serienauto).
// 3. Abtrieb +0x264..+0x26c plus (Satz+0x7d0 + Satz+0x800) * (Gewicht + Fahrwerk + Reifen) / 9, im Drift mal
//    Zeile[17].
CarInfo upgraded(const CarInfo& stock, const UpgradeSpec& spec, DriveMode mode = DriveMode::Street);

// Liest alle CarTypeInfo-Datensätze aus GLOBALB.BUN. Wirft, wenn der Chunk fehlt oder die Größe nicht passt.
std::vector<CarInfo> load_car_infos(const ChunkFile& globalb);
// Sets info.hull from <data_dir>/Cars/<name>/GEOMETRY.BIN; leaves it empty if the file or the shape is missing.
void load_car_hull(CarInfo& info, const std::string& data_dir);

// Sucht nach Namen (z.B. "RX7"); wirft mit lesbarer Meldung, wenn es den Namen nicht gibt.
const CarInfo& find_car_info(const std::vector<CarInfo>& cars, std::string_view name);

}  // namespace nfsu
