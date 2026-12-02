#pragma once
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace nfsu {

// JDLZ: LZ-Kompression der .lzc-Dateien und der Texturströme in Auto-Paketen.
// Kopf 16 Byte: "JDLZ", 02, 10, 00 00, u32 entpackt, u32 gepackt (Speed.exe 0x58d3c0 / 0x58d3f0).
// Quelle: Caliko06 docs/re/assets.md "Pipeline" Punkt 3 und tools/census/jdlz.py (Bitbelegung), eigene Umsetzung.
bool is_jdlz(ByteView data);
std::vector<uint8_t> jdlz_decompress(ByteView data);

}  // namespace nfsu
