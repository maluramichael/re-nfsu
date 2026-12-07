#pragma once
// Wann ein Auto Partikel ausstößt, wie Speed.exe, ohne D3D:
//   Car::UpdateEffects 0x4286a0 (Aufruf je Weltschritt aus 0x4210e3, nur wenn das Auto näher als 150 m an der
//   Kamera ist (0x6b7c54) und kein Verkehrsauto ist): Reifenqualm, Reifenspritzer, Überfahren, Aufsetzen,
//   Nitro und Fehlzündung beim Hochdrehen.
//   Car::EmitEffect 0x569a00: wählt die Emitterliste (Arten 1..5 je Oberfläche aus der Tabelle 0x734460, sonst
//   die Liste des Autos), setzt Ort und Geschwindigkeit und ruft ParticleEmitter_Update 0x402d30 mit -Stärke
//   für System B ([0x78e9e0], bewegt mit dem Weltschritt in 0x420b40).
//   Zusammenstoß 0x465830 -> 0x598260: Funken/Splitter je Oberfläche aus Stoßgröße und Schließgeschwindigkeit.
// Welche Partikel-Definitionen zu einer Liste gehören, steht in ihrem Gruppennamen (+0x1f0): die Oberflächentabelle
// nennt z. B. "XETT_ROAD_SK" für Qualm auf Asphalt, die Definition XETT_RoadSk_SmkA trägt genau diese Gruppe;
// Autolisten tragen die Namen der Effektarten (CARFX_NITRO -> XES_NOS_FlameA).
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/math.h"
#include "fx/particle_system.h"

namespace nfsu::fx {

// Effektarten (Namenstabelle 0x6f1bc8, gehasht von 0x5697b0).
enum class CarFx : int {
    None = 0,
    DriveOver = 1,
    DriveOver2 = 2,
    SkidSmoke = 3,
    TireSpew = 4,
    BottomOut = 5,
    DamageRadiator = 6,
    DamageEngine = 7,
    BlownTire = 8,
    DriveOnFlatTire = 9,
    Nitro = 10,
    ExhaustSmoke = 11,
    ExhaustBlowoff = 12,
    NosBlowoff = 13,
};
const char* car_fx_name(CarFx kind);  // "CARFX_NITRO" usw.

// Oberflächen-Effekttabelle (0x6ef2d0, 0x94 Byte je Oberfläche, 29 Einträge): je Zeile Gruppenname und
// Schwellen min..max, aus denen eine Stärke 0..1 wird. Zeilen: 0 Überfahren (mph), 1 Überfahren 2 (mph),
// 2 Qualm (Schlupf), 3 Spritzer (Schlupf längs), 4 Aufsetzen, 5 Stoß (Impuls), 6 Stoß (Schließgeschwindigkeit).
struct SurfaceEffects {
    const char* name;
    struct Row {
        const char* group;
        float min, max;
    } rows[7];
};
constexpr int kSurfaceCount = 29;  // 0x1d, Zeilenlänge der Tabelle 0x734460
extern const std::array<SurfaceEffects, kSurfaceCount> kSurfaceEffects;
namespace surface {
constexpr int Road = 1;
constexpr int SolidWall = 20;
constexpr int Car = 28;
}  // namespace surface

// Stufen des Qualm-Anlaufs über die Rutschzeit eines Rades (0x428776..0x4287c2):
// unter 0.15 s 0, unter 0.7 s 0.25, unter 2 s 0.5, unter 4 s 0.75, danach 1.
float skid_ramp(float slide_seconds);

// Was der Effektteil von einem Auto braucht (Felder des Autos in 0x4286a0).
struct CarFxWheel {
    Vec3 position;                 // Aufstandspunkt in der Welt (steht für die Positionsliste 5..8 des Rades, vermutet)
    bool grounded = false;         // car+0x350+i
    int surface = surface::Road;   // car+0x354+i*4
    float slip_x = 0, slip_y = 0;  // car+0x374+i*8 (vermutet: Schlupfgeschwindigkeit längs/quer in m/s)
    bool front = false;            // Spritzer nur an den Rädern 2, 3 (0x42892c: nicht 0x50000/0x60000), vermutet hinten
};

struct CarFxInput {
    int id = 1;                     // Träger-Kennung für Partikelgruppen (> 0)
    Mat4 world = Mat4::identity();  // Zeilen vorn, links, oben, Position
    Vec3 velocity;                  // car+0x70
    float speed = 0;                // car+0x3d4, m/s
    std::array<CarFxWheel, 4> wheels{};
    int ground_surface = surface::Road;        // GroundQuery__FindSurfaceBelow unter car+0x60 (0x428a3c)
    float camera_distance = 0;                 // Argument von 0x4286a0 (Abstand zur Kamera, 0x421400)
    bool human = true;                         // car+0x3d8 == 1
    bool nitro = false;                        // Nitro aktiv (0x428dfe..0x428e5e)
    float gear = 1;                            // Gang, +0.5 während des Schaltens ((car+0x10)+0x14, +0x40)
    float rpm = 0, idle_rpm = 0, max_rpm = 1;  // car+0x3e0, CarTypeInfo +0x1f0/+0x1f8
    std::vector<Mat4> exhausts;                // Auspuffmarker im Autoraum (Liste der Position 10/1, vermutet)
};

class CarEffects {
public:
    // defs müssen so lange leben wie dieses Objekt.
    CarEffects(const std::vector<ParticleEmitterDef>& defs, ParticleSystem& system);
    ~CarEffects();

    // 0x4286a0 für ein Auto. dt: Weltschritt (die Rutschzeit läuft in Echtzeit über [0x73ad34]).
    void update(const CarFxInput& car, float dt);

    // 0x465830: Stoß an position. impulse = |Impuls| (Zeile 5), closing_speed (Zeile 6), Einheiten vermutet.
    // normal: Hochachse des Emitters (das Spiel kopiert dort eine Kontaktmatrix, 0x598290; Ausrichtung vermutet).
    // velocity: Geschwindigkeit für die Zeile-6-Emitter (Zeile 5 bekommt 0, 0x465a8f..0x465a9f).
    void contact(int car_id, Vec3 position, Vec3 normal, Vec3 velocity, int surface, float impulse,
                 float closing_speed);

    // Für Tests und Anzeige: Qualmstärke je Rad aus dem letzten update (car+0x3a4+i*4).
    float skid_level(int car_id, int wheel) const;

private:
    struct CarState;
    CarState& state_for(int id);
    // 0x569a00
    void emit(CarFx kind, const CarFxInput& car, float intensity, int surface, int wheel,
              const Vec3* velocity_override);
    std::vector<Emitter>& surface_list(int row, int surface);

    const std::vector<ParticleEmitterDef>& defs_;
    ParticleSystem& system_;
    // Tabelle 0x734460: je Zeile und Oberfläche die Emitter der Definitionen mit diesem Gruppennamen.
    std::vector<std::vector<Emitter>> surface_lists_;
    std::vector<std::unique_ptr<CarState>> cars_;
};

}  // namespace nfsu::fx
