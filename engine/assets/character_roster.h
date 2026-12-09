#pragma once
// Straßenrennfahrer und ihre Ranglisten: FrontEnd/FrontB.lzc Chunk 0x34a03 (6400 Byte, Lader 0x5a36a0 legt Nutzlast und
// Nutzlast+0x300 nach [0x734410] und [0x734414]). Erst 64 Namen zu 12 Byte {u32 id, char name[8]}, dann je Event
// 44 Byte {u32 id, u8 map[40]}: vier Listen zu 10 Fahrernummern in der Reihenfolge Kategorie 0, 2, 3, 1 (Leser
// UrlRankScreen::Show 0x4e9e90, Career::GetLastWonEventTextRow 0x5a2690). Quelle: Caliko06 docs/re/assets.md,
// Chunkzeile 0x00034a03.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"

namespace nfsu {

constexpr int kRankCategories = 4;
constexpr int kRankRows = 10;

class CharacterRoster {
public:
    static CharacterRoster load(const ChunkFile& frontb);

    bool empty() const { return events_.empty(); }
    // Name des Fahrers mit dieser Nummer, leer bei einer Nummer ohne Eintrag (0x4e9f42: id muss der Stelle gleichen).
    std::string name(uint8_t racer) const;
    // Die zehn Fahrernummern der Kategorie für das Event mit dieser Position in der Tabelle (id 0..127), die
    // Reihenfolge der Datei: Platz 10 zuerst, Platz 1 zuletzt.
    std::array<uint8_t, kRankRows> ranking(size_t event, int category) const;

private:
    struct Racer {
        uint32_t id = 0;
        std::string name;
    };
    std::vector<Racer> racers_;
    std::vector<std::array<uint8_t, 40>> events_;
};

}  // namespace nfsu
