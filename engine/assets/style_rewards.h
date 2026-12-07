#pragma once
// Belohnungen für Style-Punkte: Global/GLOBALB.BUN Chunk 0x34a08, Zeilen zu 0x20 Byte (Lader 0x5a01d0):
// +0 Schwelle, +4 Art (s16), +8 Wert, +0x1c Sprachtext. Art 0 = Vinylgruppe mit Stufe (Hash z. B. von "TEAR1"), Art 2 =
// Teilhash eines Vinyls oder von "ALLCARS_BODY_n", Art 3 = Sponsorauto. Eine Zeile gilt ab Punktestand >= Schwelle
// (0x4aa970), eine Sache ohne Zeile ist nicht frei (0x4aa9d0). Quellen: Caliko06 docs/re/unlock.md,
// census/names_unlock.tsv.
#include <cstdint>
#include <vector>

#include "assets/chunk.h"

namespace nfsu {

enum class StyleRewardKind : uint16_t { VinylGroup = 0, Name = 1, Vinyl = 2, SponsorCar = 3 };

struct StyleReward {
    int threshold = 0;
    StyleRewardKind kind = StyleRewardKind::VinylGroup;
    uint32_t value = 0;
    uint32_t name = 0;  // +0x1c: Sprachtext für den Hinweis ("the Tear Level 1 Vinyls.", 0x49eb4d)
};

// Leer, wenn die Datei den Chunk nicht hat.
std::vector<StyleReward> load_style_rewards(const ChunkFile& globalb);

}  // namespace nfsu
