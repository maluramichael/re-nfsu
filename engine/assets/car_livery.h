#pragma once
// Beklebung eines Autos aus den gewählten Teilen: Aufkleber (Slots 19..29 mit den Texturteilen 59..114) und Vinyls
// (Slots 31..34 mit den Farben 42..57). Ohne D3D. Quellen: CarRenderInfo::UpdateDecalTextures 0x56c3d0 (Name:
// Caliko06 census/names.tsv), CompositeSkin 0x5a9ce0, PresetRide::ApplyToRide 0x4b26f0.
// Slotnamen: Speed.exe 0x6f0970 (DECAL_HOOD, ..., VINYL_LAYER0, VINYL_COLOUR0_0, DECAL_HOOD_TEX0).
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "assets/car_parts.h"

namespace nfsu {

// Gewählte Teile wie in einem Preset (assets/car_presets.h): (Slot, Hash).
using CarPartChoices = std::vector<std::pair<uint8_t, uint32_t>>;

constexpr int kDecalZones = 7;     // Haube, Frontscheibe, Heckscheibe, Türen links/rechts, Seitenteile links/rechts
constexpr int kDecalsPerZone = 8;  // DUMMY_DECAL1..8

// Zone eines Geometrie-Slots mit Aufkleberflächen, sonst -1: 19..25 sind die Zonen 0..6, die Breitbauslots 26..29
// teilen sich die Zonen der Türen und Seitenteile (CarRenderInfo 0x56a130: slot - 19, über 25 slot - 23).
int car_decal_zone(int slot);

// Textur je Zone und Platz, 0 = leer (dort zeichnet das Spiel nichts).
using CarDecalTextures = std::array<std::array<uint32_t, kDecalsPerZone>, kDecalZones>;

// UpdateDecalTextures 0x56c3d0: Die Zone zählt, wenn in Slot 19 + Zone ein Teil mit SIZE und SHAPE steckt, die Haube
// zusätzlich nur mit Haubenteil (Slot 8). Platz k kommt aus Slot 59 + 8 * Zone + k: dessen Teil nennt in NAME den
// Marken-Hash, der mit "_SQUARE", "_RECT" oder "_WIDE" (nach SHAPE) weitergehasht die Textur ergibt.
CarDecalTextures car_decal_textures(const CarPartDatabase& db,
                                    const std::array<const CarPart*, kDecalZones>& zone_parts, bool has_hood,
                                    const CarPartChoices& choices);

// Eine Vinyl-Ebene der Lackhaut.
struct CarVinylLayer {
    const CarPart* part = nullptr;
    std::string texture;                      // "<AUTO>_<TEXTURE>" in Cars/<AUTO>/VINYLS.BIN, Maske "<texture>_MASK"
    bool remap = false;                       // REMAP != 0: R, G, B der Textur sind Anteile der drei Farben
    std::array<const CarPart*, 3> colours{};  // Farbteile (Slot 30), nullptr = Rot, Grün, Blau
};

// Die Ebenen in Zeichenreihenfolge (Slots 31..34). Ein Vinylteil wird über sein Attribut TEXTURE_NAME gefunden
// (0x4bc790); ein Teil, das schon in einer früheren Ebene steckt, entfällt (CompositeSkin).
std::vector<CarVinylLayer> car_vinyl_layers(const CarPartDatabase& db, const std::string& car,
                                            const CarPartChoices& choices);

}  // namespace nfsu
