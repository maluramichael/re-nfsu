#pragma once
// Auto-Datenbanken aus Global/GLOBALB.BUN: Teile-Datenbank (0x80034602), CarTypeInfo (0x34600), Materialien (0x135200).
// Quellen: Caliko06 docs/re/car_assets.md Abschnitte 2 und 3, docs/re/tuning.md Abschnitt 1, docs/re/assets.md
// (Tabelle "Chunk ids"), tools/re/carinfo.py (Layout der Teile-Records). Nur Lesen, kein D3D.
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "assets/chunk.h"
#include "core/hash.h"
#include "core/math.h"

namespace nfsu {

// Lack eines Tuners ohne Wahl (Vorgabe des Nachbaus, nicht aus dem Spiel gelesen).
constexpr const char* kDefaultCarPaint = "GLOSS_L1_COLOR05";

// Slot eines Teils = Typbyte CarPart+0x10 = Index in RideInfo+0x44c (Caliko06 car_assets.md Abschnitt 2,
// Namenstabelle Speed.exe 0x6f0970; garage.md "Slot index = part type byte").
enum class CarSlot : uint8_t {
    Base = 0,
    FrontBumper = 1,
    RearBumper = 2,
    LeftMirror = 3,
    RightMirror = 4,
    Body = 5,
    WideBody = 6,
    Roof = 7,
    Hood = 8,
    Trunk = 9,
    Skirt = 10,
    Spoiler = 11,
    Engine = 12,
    Headlight = 13,
    Brakelight = 14,
    Exhaust = 15,
    Brake = 16,
    Wheel = 17,
    LicensePlate = 18,
    DecalHood = 19,  // 19..25 Aufkleberzonen: Haube, Front-, Heckscheibe, Türen, Seitenteile
    BasePaint = 30,
    VinylLayer = 31,  // 31..34
    PaintEngine = 37,
    PaintSpoiler = 38,
    PaintBrake = 39,
    PaintExhaust = 40,
    PaintRim = 41,
    VinylColour = 42,   // 42..57, vier je Vinylebene
    Decal = 58,         // the decals themselves, one black and one white per brand
    DecalTexture = 59,  // 59..114, acht je Zone
    WindowTint = 115,
    Neon = 116,
    CollisionVolume = 119,
};

// CarRenderInfo 0x56a130 und Render 0x56dc30 behandeln die Slots 0..0x1d als Geometrie.
constexpr int kGeometrySlotCount = 0x1e;

// Attributschlüssel (bStringHash des Namens, Werte aus den Spieldaten; Caliko06 car_assets.md Abschnitt 2).
// Als Zahlen geschrieben, weil v141 string_hash im constexpr-Kontext als Überlauf warnt; test_car_model prüft die
// Namen.
namespace car_attr {
constexpr uint32_t Material = 0x6ba02c05;     // Materialhash (Lack, Scheibentönung), Render 0x56dc30
constexpr uint32_t HideSlot = 0xe80a3b62;     // blendet einen Slot aus, RideInfo::UpdatePartsEnabled 0x57ea80
constexpr uint32_t TextureName = 0x10c98090;  // "TEXTURE_NAME", gelesen in GetUsedCarTextureInfo 0x580b00
constexpr uint32_t InnerRadius = 0xeb0101e2;  // "INNER_RADIUS", Felgengröße in Zoll, CarRenderInfo 0x56a130
constexpr uint32_t OuterRadius = 0xce7d8db5;  // "OUTER_RADIUS"
constexpr uint32_t Red = 0x0000d99a;          // "RED", Lackfarbe, GetPartColor 0x4d77a0
constexpr uint32_t Green = 0x02ddc8f0;        // "GREEN"
constexpr uint32_t Blue = 0x00136707;         // "BLUE"
}  // namespace car_attr

// Ein Record der Teile-Datenbank, 0x30 Byte (Caliko06 tools/re/carinfo.py parts(), car_assets.md Abschnitt 2):
// +0 Namensoffset, +4 Autohash, +8 Teilehash, +0xc Markenhash, +0x10 Typ (= Slot), +0x11 Stufe, +0x12 Unterindex,
// +0x14 erster Attributindex, +0x1c Attributzahl (u16), +0x20..+0x2c Solid-Hash je LOD A..D (0 = keins).
struct CarPart {
    std::string name;
    uint32_t car_hash = 0;
    uint32_t part_hash = 0;
    uint32_t brand_hash = 0;
    uint8_t slot = 0;
    uint8_t level = 0;
    uint8_t sub = 0;
    std::array<uint32_t, 4> lod_solids{};
    std::vector<std::pair<uint32_t, uint32_t>> attributes;

    // Wert eines Attributs; false, wenn das Teil es nicht hat.
    bool attribute(uint32_t key, uint32_t& value) const;
    uint32_t attribute_or(uint32_t key, uint32_t fallback) const;

    // Solid-Hash für eine Detailstufe (0 = A). Fehlt A, nimmt das Spiel B (CarRenderInfo 0x56a130, Rückfall auf +0x24).
    uint32_t solid_for_lod(int lod) const;
};

class CarPartDatabase {
public:
    static CarPartDatabase load(const ChunkFile& globalb);

    const std::vector<CarPart>& parts() const { return parts_; }
    uint32_t declared_attribute_count() const { return declared_attributes_; }

    // Alle Teile eines Autos (Autohash) für einen Slot.
    std::vector<const CarPart*> parts_for(uint32_t car_hash, CarSlot slot) const;
    // Serienteil: Stufe 0 und Unterindex 0. nullptr, wenn das Auto in diesem Slot nichts hat.
    // Wirft, wenn mehrere Records passen (dann wäre die Regel falsch).
    const CarPart* stock_part(uint32_t car_hash, CarSlot slot) const;
    // Teil über seinen Namen im Stringpool (z. B. "GLOSS_L1_COLOR05"), nur im angegebenen Slot.
    const CarPart* find_by_name(CarSlot slot, const std::string& name) const;
    // Zeichenkette im Namenspool (0x34606); Attribute wie TEXTURE nennen ihren Wert als Offset (0x57cc30).
    // Leer, wenn der Offset außerhalb liegt.
    std::string string_at(uint32_t offset) const;

private:
    std::vector<CarPart> parts_;
    std::string names_;
    uint32_t declared_attributes_ = 0;
};

// Rad aus CarPhysicsInfo (CarTypeInfo+0x110), je Rad 0x30 Byte ab +0x10 (Caliko06 tuning.md Abschnitt 1:
// Fahrwerk senkt "wheel y +0x18/0x48/0x78/0xa8"; CarRenderInfo 0x56a130 liest die Kopie
// RideInfo+0x70/+0xa0/+0xd0/+0x100; FUN_0056c250 liest +0x24 Breite und +0x2c/+0x30 Spur aus
// CarTypeInfo+0x134/+0x13c/+0x140).
struct CarWheel {
    Vec3 hub;              // +0x00 Nabe relativ zum Fahrzeugursprung (x vorn, y links, z oben)
    float radius = 0;      // +0x10
    float width = 0;       // +0x14, Render 0x56dc30 skaliert das Rad-Solid in y mit width / 0.184
    float track = 0;       // +0x1c, äußere Radebene (mit Vorzeichen der Seite), Serienkarosserie
    float wide_track = 0;  // +0x20, dasselbe mit Breitbau (Slot 6 belegt)
};

// Turbocharger, in the same record as the engine sound but chosen by the turbo level (0x526420).
struct TurboSoundInfo {
    int spool_volume = 0;     // +0x00, 0..0x7fff
    int blow_off_volume = 0;  // +0x02
    float full = 0;           // +0x10 the whistle is at its loudest here
};

// How the engine of a car sounds, one record of 0x64 bytes per engine level from CarTypeInfo+0x9c0 (Speed.exe 1.4,
// 0x526420). Speeds are in 1/10000 of the highest engine speed, times in ms. Used by audio/engine_sound.h.
struct EngineSoundInfo {
    int nitrous_volume = 0;    // +0x06, 0..0x7fff, by the level of the engine too (0x527220, 0x52776e)
    int engine_volume = 0;     // +0x0a, 0..0x7fff
    int exhaust_volume = 0;    // +0x0c
    int up_drop = 0;           // +0x14 shifting up: the speed falls by this
    int up_drop_ms = 0;        // +0x16
    int up_over = 0;           // +0x18 then starts this far above the real speed and joins it
    int up_over_ms = 0;        // +0x1a
    int up_push_ms = 0;        // +0x1c extra volume at that moment
    float up_push = 0;         // +0x20 its share
    int down_drop = 0;         // +0x28 shifting down: falls by this
    int down_drop_ms = 0;      // +0x2a
    int down_blip = 0;         // +0x2c then rises this far above the real speed
    int down_blip_ms = 0;      // +0x2e
    int down_fall = 0;         // +0x30 and comes down again by this
    int down_fall_ms = 0;      // +0x32
    float down_join = 0;       // +0x34 ms per unit until it is back at the real speed
    int view_angle = 0;        // +0x3c 0 only the exhaust .. 1024 only the engine: behind the car
    int hood_view_angle = 0;   // +0x3e and from the hood camera
    double surge_seconds = 0;  // +0x40 build-up at high speed under load, for gear ratio 1
    float surge_shift = 0;     // +0x44 what an upshift takes from it
    float surge_volume = 0;    // +0x48 what it adds to both volumes
    float surge_engine = 0;    // +0x4c how far the engine follows the louder exhaust
    int surge_fall_ms = 0;     // +0x50
    int pitch = 0;             // +0x52, 0x3fff = twice as high
};

// CarTypeInfo, 0xc90 Byte je Auto, 35 Autos (Lader 0x57c8b0; Caliko06 tuning.md Abschnitt 1, carinfo.py cars()).
struct CarTypeInfo {
    int index = 0;
    std::string name;           // +0x00, z. B. "RX7", Ordner unter Cars/
    std::string geometry_path;  // +0x40, "CARS\RX7\GEOMETRY.BIN"
    std::string maker;          // +0xc0
    uint32_t usage = 0;         // +0xc54: 0 Tuner, 2 Verkehr
    int price = 0;              // +0xc7c Kaufpreis (Career::BuyCar 0x5a2540)
    // +0xc58 (16 Bit): 0 = steht immer in den Autolisten, sonst erst nach der Freischaltung (0x4bc170, Caliko06
    // unlock.md "State").
    uint16_t unlock_group = 0;
    // Verkehrswahl (0x57d000, 0x57cfa0): Gewicht je Bezirk (+0xc60, 5 f32) und Lack-ids (+0xc80, Anzahl +0xd9).
    std::array<float, 5> traffic_weight{};
    std::vector<uint8_t> traffic_paints;  // Lack-id n = <AUTO>_SKINn (Zuordnung vermutet)
    uint32_t rim_outer_radius = 0;        // +0xdc Reifen-Außenmaß in Zoll, wählt die Felgen (0x50e7c0)
    std::array<CarWheel, 4> wheels{};     // Reihenfolge der Daten: vorn links, vorn rechts, hinten rechts, hinten links
    std::array<EngineSoundInfo, 4> engine_sound{};  // per engine level
    std::array<TurboSoundInfo, 4> turbo_sound{};    // per turbo level

    bool is_traffic() const { return usage == 2; }
    uint32_t hash() const { return string_hash(name); }
    std::string label() const { return maker.empty() ? name : maker + " " + name; }  // "VOLKSWAGEN GOLF"
    // Abstand Ursprung zu Boden (positiv): Radius minus Nabenhöhe, gemittelt über die Räder.
    float ground_offset() const;
};

std::vector<CarTypeInfo> load_car_types(const ChunkFile& globalb);

// Material (Shaderparameter) aus Chunk 0x135200, 160 Byte: Hash +0xc, Name +0x14, Farbparameter ab +0x30.
// Umrechnung in Shaderkonstanten wie Speed.exe 0x40fae0 (Caliko06 car_assets.md Abschnitt 3).
struct CarMaterial {
    uint32_t hash = 0;
    std::string name;
    Vec3 diffuse_min;          // rgb(+0x34) * (+0x30)
    Vec3 diffuse_range;        // rgb(+0x44) * (+0x40) - diffuse_min
    float alpha = 1;           // +0x50, DiffuseMin.w
    float alpha_range = 0;     // (+0x54) - (+0x50), DiffuseRange.w
    Vec3 specular_min;         // rgb(+0x60) * (+0x5c)
    Vec3 specular_range;       // rgb(+0x70) * (+0x6c) - specular_min
    float specular_power = 0;  // (+0x58), im Spiel noch mal globalem Faktor [0x7070d4]
    float envmap_power = 0;    // +0x7c
    Vec3 envmap_min;           // rgb(+0x84) * (+0x80) * 0.5
    Vec3 envmap_range;         // rgb(+0x94) * (+0x90) * 0.5 - envmap_min
};

std::vector<CarMaterial> load_materials(const ChunkFile& globalb);

}  // namespace nfsu
