#pragma once
#include <cstdint>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

// Ein Lampen-Flare (Record 0x50 Byte in 0x00135102 unter 0x80135100, im TRACKB<id>.lzc).
// Belegt aus dem Lader LightPack_Load 0x540f10 (Kopf 0x135101 muss bei +8 Version 3 haben, Zahl bei +0x30,
// Records 16-Byte-ausgerichtet, je 0x50 Byte in die Liste +0x38 gehängt) und LampFlare_ProjectAndFade 0x5447c0:
//   +0x00/+0x04 Listenzeiger, +0x08 Kennung, +0x0c u8 an, +0x0d s8 Typ (Tabelle 0x6f4150), +0x0e s16 Flags
//   (Bit 0 beidseitig), +0x10 Position, +0x1c gespiegelte Höhe (999.0 = noch nicht berechnet), +0x20 Richtung,
//   +0x2c s16 Sektion (Sortierschlüssel 0x540c50, Gruppierung 0x540d20).
// In TRACKB1001: 425 Records, alle Typ 9, Flags 0, 416 mit Richtung (0, 0, -1), 9 geneigt.
struct LampFlare {
    uint32_t key = 0;
    bool enabled = false;
    int8_t type = 0;
    int16_t flags = 0;
    Vec3 position;
    Vec3 direction;
    int16_t section = 0;
};

// Lampen einer Sektion mit Hüllquader (0x540d20 setzt Zahl, ersten Record und Quader je Eintrag der Tabelle
// 0x740b50: Index = id % 100 + (id / 100) * 10, 0x30 Byte je Eintrag).
struct LampFlareSection {
    int16_t id = 0;
    std::vector<LampFlare> lamps;
    Vec3 lo, hi;
};

// Alle Lampen eines TRACKB, nach Sektion gruppiert und in jeder Sektion in Dateireihenfolge (stabil sortiert
// wie 0x564990 mit 0x540c50: kleiner-gleich).
std::vector<LampFlareSection> load_lamp_flares(const ChunkFile& trackb);

}  // namespace nfsu
