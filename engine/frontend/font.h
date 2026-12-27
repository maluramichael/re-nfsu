#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "assets/chunk.h"

namespace nfsu::frontend {

// Ein Zeichen einer FEng-Schrift (Eintrag der Glyphentabelle im FNTF-Block).
// Felder nach dem Zeichnen eines Zeichens FUN_004f4790 und der Breitenmessung FUN_004f4d00:
// +0 u16 Zeichen, +2 u8 Breite, +3 u8 Höhe, +4 u16 u, +6 u16 v (Pixel in der Schrifttextur),
// +9 s8 Versatz x, +0xa s8 Versatz y, +0xb u8 number of kerning pairs, +0xc u16 first pair, +0xe s16 Vorschub.
struct Glyph {
    char16_t code = 0;
    uint8_t width = 0;
    uint8_t height = 0;
    uint16_t u = 0;
    uint16_t v = 0;
    int8_t x_offset = 0;
    int8_t y_offset = 0;
    int16_t advance = 0;
    uint8_t pair_count = 0;
    uint16_t first_pair = 0;
};

// Kerning (0x6387f0): how far a glyph moves when it follows this character.
struct KerningPair {
    char16_t previous = 0;
    int8_t amount = 0;
};

// FEng-Schrift (Chunk 0x30201, Lader FEngFont_Load 0x4f4420 / FEngFont_Init 0x4f44c0):
//   +0x000 Schriftname, +0x100 Name der Textur, +0x200 FNTF-Block:
//   FNTF +0x0a u16 Zeichenanzahl, +0x0c Flags (0x40000: Einträge 16 statt 12 Byte), +0x12/+0x13 zwei Bytes,
//   deren Summe die Zeilenhöhe ist (Knoten +0x24), +0x14 Offset der Glyphentabelle, +0x18 offset of the kerning
//   table (0 = none): s32 number of pairs, then per pair u16 previous character, s8 amount, one unused byte.
// Schlüssel: feng_hash(Schriftname) bzw. feng_hash(Texturname), die Textur steht in einem TPK
// (GLOBALA.BUN, Languages/LanguageTextures.bin).
struct Font {
    std::string name;
    std::string texture_name;
    uint32_t hash = 0;
    uint32_t texture_hash = 0;
    float line_height = 0;
    std::vector<Glyph> glyphs;  // nach Zeichen sortiert
    std::vector<KerningPair> pairs;

    const Glyph* find(char16_t c) const;
    // Where the glyphs of a line stand, from 0 at its start: advance and kerning (0x4f48b0). Unknown characters are
    // left out.
    struct Placed {
        const Glyph* glyph;
        float x;
    };
    std::vector<Placed> place(std::u16string_view line) const;
    // Breite einer Zeile in Pixeln der Schrift (Summe der Vorschübe, FUN_004f4d00). Without kerning, as in the
    // original: it passes the address of the previous character there (0x4f4e09), so that no pair ever matches.
    float line_width(std::u16string_view line) const;
};

// Alle Schriften einer Datei (Languages/<Sprache>.bin, Global/GLOBALA.BUN).
std::vector<Font> load_fonts(const ChunkFile& file);

// Schriftsuche wie FUN_004f43d0: zuerst nach Hash, dann über die Ersatztabelle in Speed.exe 0x6f9490
// (ein Paar: FONT_CONDUITMDITCTT38BI 0x9583aa1a -> CONDUITMDITC_TT21I 0x5b9d88b9). nullptr, wenn nicht da.
const Font* find_font(const std::vector<Font>& fonts, uint32_t hash);

// Texturkoordinaten eines Zeichens auf einer Schrifttextur tw x th (Menü und HUD).
// Abweichung von FUN_004f4790, dort (u - 1) .. (u + Breite + 1): Der Atlas legt die nächste Glyphe schon zwei
// Texel neben die Zelle; mit dem vollen Rand griff der bilineare Filter beim Vergrößern einen halben Texel
// darüber hinaus und zog Stücke des Nachbarn als helle Linien an den Zellrand. Mit u - 0,5 .. u + Breite + 0,5
// treffen alle Abgriffe nur die Glyphe und ihren leeren Rand (Alpha 0). Test frontend_glyph_uv.
struct GlyphUv {
    float u0, v0, u1, v1;
};
inline GlyphUv glyph_uv(const Glyph& g, float tw, float th) {
    return {(float(g.u) - 0.5f) / tw, (float(g.v) - 0.5f) / th, (float(g.u) + g.width + 0.5f) / tw,
            (float(g.v) + g.height + 0.5f) / th};
}

}  // namespace nfsu::frontend
