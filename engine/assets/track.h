#pragma once
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

// Knoten der Rennroute (0x34149, 0x14 Byte: +0 f32 x, +4 f32 y, +8 u8 Pfadindex), z = 0.
// Quelle: Caliko06 docs/re/track.md Abschnitt "Structures" (Node 0x14).
std::vector<Vec3> load_track_path(const ChunkFile& trackb);

}  // namespace nfsu
