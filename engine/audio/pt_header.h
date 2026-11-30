#pragma once
// EA-Tonkopf "PT\0\0": Kopf jedes Musik-/Sprachstroms (SCHl) und jeder Probe in einer Soundbank (BNKl).
// Quelle: Speed.exe SNDI_gettag 0x659c80 (Tag-Syntax) und SNDI_patchtohdr 0x655b80 (Bedeutung und
// Vorgaben); Caliko06 docs/re/sound.md Abschnitt 1, tools/re/ast.py.
#include <cstddef>
#include <cstdint>

#include "core/bytes.h"

namespace nfsu::audio {

// Codec-Nummern (Tag 0xA0). Zuordnung zu den Dekodern: Schalter in 0x6565d0
// (8 -> Platz 1, 9 -> 0, 10 -> 2, 4 -> 3, 0x16 -> 4, 0x10 -> 5, 0x17 -> 6, Tabelle 0x716474).
enum class Codec : uint8_t {
    Pcm16 = 8,   // 16 Bit little-endian (in den Bänken gemessen: glatter Verlauf nur bei LE)
    Pcm8 = 9,    // in den Spieldaten nicht benutzt
    EaXa = 10,   // EA-XA, Dekoder 0x65fad0; Vorgabe, wenn Tag 0xA0 fehlt
};

struct SoundHeader {
    uint32_t rate = 22050;       // Tag 0x84; Vorgabe 0x5622 (0x655b80)
    uint8_t channels = 1;        // Tag 0x82; Vorgabe 1
    uint8_t codec = 10;          // Tag 0xA0; Vorgabe 10 (EA-XA)
    uint8_t version = 0;         // Tag 0x80 (in allen Dateien 2)
    uint32_t sample_count = 0;   // Tag 0x85: Proben je Kanal
    bool has_loop = false;       // Tags 0x86/0x87 vorhanden (nur in Bänken)
    uint32_t loop_start = 0;     // Tag 0x86: erste Probe der Schleife
    uint32_t loop_end = 0;       // Tag 0x87: letzte Probe der Schleife (einschließlich)
    bool has_data_offset = false;
    uint32_t data_offset = 0;    // Tag 0x88: Datenbeginn, in Bänken relativ zum BNKl-Anfang
};

// Liest den Kopf ab view[pt_offset] ("PT\0\0", danach Tags) bis zum Ende-Tag 0xFF.
// Wirft std::runtime_error, wenn die Kennung fehlt oder die Tags über das Ende laufen.
SoundHeader parse_pt_header(ByteView view, size_t pt_offset);

}  // namespace nfsu::audio
