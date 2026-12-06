#pragma once
// Wechselanteile der Blöcke: die Huffman-Codes aus MPEG-1 (ISO 11172-2, Tabellen B.5c bis B.5f), die auch MAD
// benutzt (MultimediaWiki "Electronic Arts MAD"). Nach jedem Lauf/Wert-Code folgt ein Vorzeichenbit; den
// Aufbau hinter dem Escape-Code liest der Aufrufer (bei MAD anders als bei MPEG-1).
#include "media/bit_reader.h"

namespace nfsu::media {

struct AcSymbol {
    enum Kind : uint8_t { Invalid, RunLevel, EndOfBlock, Escape };
    Kind kind = Invalid;
    uint8_t bits = 0;   // Länge des Codes ohne Vorzeichenbit
    uint8_t run = 0;    // Nullen vor dem Wert
    uint8_t level = 0;  // Betrag
};

// Liest das nächste Zeichen und verbraucht seinen Code. Kind Invalid: kein gültiger Code.
AcSymbol read_ac_symbol(MadBitReader& bits);

}  // namespace nfsu::media
