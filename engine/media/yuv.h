#pragma once
// YUV 4:2:0 im Videobereich (BT.601, Schwarz = 16, Weiß = 235) nach 32-Bit-BGRA für die Anzeige.
// Die Filme nutzen diesen Bereich: die schwarzen Balken haben Y = 16 (gemessen an GR05_ENG.mad).
#include <cstddef>
#include <cstdint>

#include "media/mad_decoder.h"

namespace nfsu::media {

// Schreibt frame.height Zeilen zu frame.width Pixeln (0xFFRRGGBB) ab dst, Zeilenabstand pitch_bytes.
void yuv_to_bgra(const YuvFrame& frame, uint8_t* dst, ptrdiff_t pitch_bytes);

}  // namespace nfsu::media
