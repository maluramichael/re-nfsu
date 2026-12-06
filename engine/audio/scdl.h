#pragma once
// SCDl: Tonblock eines EA-Stroms. Er steht so in den Strombänken (.ast, stream_bank.h) und zwischen den
// Bildern der Filme (.mad, media/ea_movie.h). Aufbau laut Speed.exe 0x6505f0:
//   +0 "SCDl", +4 Größe, +8 Proben je Kanal (Bit 31 ausgeblendet), +0xc je Kanal ein u32-Offset,
//   Kanaldaten (EA-XA, ea_xa.h) ab +0xc + 4 * Kanäle + Offset.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "audio/ea_xa.h"
#include "core/bytes.h"

namespace nfsu::audio {

// Dekodiert einen ganzen Block (chunk beginnt bei "SCDl"). Je Kanal ein Dekoder, der Verlauf läuft über die
// Blöcke weiter. out wird auf Proben * Kanäle gesetzt (verschränkt). Rückgabe: Proben je Kanal.
size_t decode_scdl(ByteView chunk, std::vector<EaXaDecoder>& decoders, std::vector<int16_t>& out);

}  // namespace nfsu::audio
