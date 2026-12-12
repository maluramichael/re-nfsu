#pragma once
// Bauplan der Magazin-Titelseiten: Chunk 0x30230 in GLOBALB.BUN (Lader 0x51c180, Auswahl 0x51a8d0).
// Acht Anzahlen (u32), danach acht Tabellen mit fester Satzlänge. Jeder Satz beginnt mit zwei Listenzeigern
// (8 Byte, im Abbild des Originals sind das die Knoten einer doppelt verketteten Liste, in der Datei Reste).
// Die Titelseite entsteht im Spiel aus Zufallswahlen: Platz -> Variante -> je eine Wahl aus fünf Listen.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/chunk.h"

namespace nfsu {

constexpr uint32_t kMagazineCoverChunk = 0x30230;
constexpr int kCoverChoiceLists = 5;
constexpr int kCoverListCapacity = 16;

// Tabelle 1: Zeitungskopf (`IT_MAST` ...). Satz 0 ist der leere Kopf.
struct CoverMasthead {
    uint32_t variant = 0;  // +8
    uint32_t texture = 0;  // +0xc
};

// Tabelle 2: Lage der Schlagzeile (Satzlänge 0xa8, davor Quelltextreste).
struct CoverHeadline {
    float x = 0, y = 0;              // +0x94, +0x98
    float scale_x = 1, scale_y = 1;  // +0x9c, +0xa0
    uint32_t color = 0;              // +0xa4
};

// Tabelle 3: Fahrzeugmodell der Titelseite.
struct CoverModel {
    uint32_t id = 0;       // +8
    uint32_t texture = 0;  // +0xc
};

// Tabelle 4: Hintergrund.
struct CoverBackground {
    uint32_t variant = 0;  // +8
    uint32_t texture = 0;  // +0xc
    uint32_t group = 0;    // +0x10
};

// Tabelle 5: Kamera der Fahrzeugpose `Angle_n`, elf Werte ab +0xc (als float).
struct CoverPose {
    uint32_t name = 0;  // +8
    std::array<float, 11> values{};
};

// Tabelle 6: Variante. Je Liste eine Anzahl (+0x10, +0x14, +0x18, +0x1c, +0x20) und bis zu 16 Indizes in die
// Tabellen Zeitungskopf (1), Schlagzeile (2), Modell (3), Hintergrund (4), Pose (5), ab +0x28 im Abstand 0x40.
// Index -1 beim Modell: kein Modellfoto.
struct CoverVariant {
    uint32_t name = 0;  // +8
    std::array<int32_t, kCoverChoiceLists> count{};
    std::array<std::array<int32_t, kCoverListCapacity>, kCoverChoiceLists> index{};
};

// Tabelle 7: je Platz der Name (+8) und die möglichen Varianten (Anzahl +0xc, Indizes in Tabelle 6 ab +0x10).
struct CoverSlot {
    uint32_t name = 0;
    std::vector<int32_t> variants;
};

struct MagazineCoverData {
    std::vector<uint32_t> names;  // Tabelle 0: Hash der Magazinnamen
    std::vector<CoverMasthead> mastheads;
    std::vector<CoverHeadline> headlines;
    std::vector<CoverModel> models;
    std::vector<CoverBackground> backgrounds;
    std::vector<CoverPose> poses;
    std::vector<CoverVariant> variants;
    std::vector<CoverSlot> slots;
};

// Wirft std::runtime_error, wenn der Chunk fehlt oder seine Größe nicht zu den Anzahlen passt.
MagazineCoverData load_magazine_cover_data(const ChunkFile& globalb);

}  // namespace nfsu
