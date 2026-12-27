#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>

#include "assets/chunk.h"

namespace nfsu::frontend {

inline constexpr uint32_t kCancelLabel = 0x541389e5;  // "Cancel"

// Sprachtexte (Chunk 0x39000, je eine Datei Languages/<Sprache>.bin). Lader Speed.exe 0x59fce0,
// Suche 0x59fc00 -> binäre Suche 0x59fb80. Format laut Caliko06 tools/re/lang.py (Kopfkommentar):
//   +0x00 u32 Offset Zeichentabelle (u32 n, dann n x u16 Unicode)
//   +0x04 u32 Anzahl, +0x08 u32 Offset Tabelle {u32 Hash, u32 Textoffset} (nach Hash sortiert)
//   +0x0c u32 Offset der Texte (nullterminierte Bytes)
// Hash = bStringHash(Labelname) wie in core/hash.h, z. B. "MU_MAIN_QUICK_RACE" -> 0x961626db.
class LanguageTable {
public:
    static LanguageTable load(const ChunkFile& file);

    // nullptr, wenn der Hash fehlt.
    const std::u16string* find(uint32_t hash) const;
    size_t size() const { return strings_.size(); }
    // false for a placeholder: a Western copy carries Chinese.bin with 22 of its 3846 texts filled.
    bool filled() const;

private:
    std::unordered_map<uint32_t, std::u16string> strings_;
};

// UTF-16 -> UTF-8, für Logs und Tests.
std::string to_utf8(const std::u16string& s);

}  // namespace nfsu::frontend
