#pragma once
// Preset-Autos (PresetRide, Chunk 0x30220 in FrontEnd/FrontB.lzc, 184 Zeilen zu 0x408 Byte): die Autos der
// Karrieregegner. Zeile: +0/+4 Listenzeiger, +8 char[0x20] Autotyp (CarTypeInfo-Name), +0x28 char[0x20] Schlüssel
// (groß geschrieben gehasht = Preset-Hash der Gegnerzeile EventDesc +0xd4 +0xc), +0x48 120 Paare (Slot, Teilhash).
// Quelle: Caliko06 docs/re/rivals.md 1.2 (0x4b2640, 0x4b26f0). Nur sichtbare Teile, keine Leistungsstufen.
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "assets/chunk.h"

namespace nfsu {

struct CarPreset {
    std::string car;   // CarTypeInfo-Name
    std::string key;   // z. B. "TERRY_FOCUS_1"
    uint32_t hash = 0;
    std::vector<std::pair<uint8_t, uint32_t>> parts;  // (Slot, Teil), nur belegte Plätze
};

std::vector<CarPreset> load_car_presets(const ChunkFile& frontb);
const CarPreset* find_car_preset(const std::vector<CarPreset>& presets, uint32_t hash);  // nullptr = keins

}  // namespace nfsu
