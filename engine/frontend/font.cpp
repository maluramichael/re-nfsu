#include "frontend/font.h"

#include <algorithm>
#include <stdexcept>

#include "frontend/feng_hash.h"

namespace nfsu::frontend {
namespace {
constexpr uint32_t kFontDef = 0x00030201;
constexpr uint32_t kFntfMagic = 0x46544e46;  // "FNTF"
constexpr uint32_t kWideGlyphs = 0x40000;    // FUN_004f4d00: Eintragsgröße 0xc + 4, wenn Flag 0x40000

std::string ascii(ByteView v) {
    size_t n = 0;
    while (n < v.size && v.data[n] != 0) ++n;
    return std::string(reinterpret_cast<const char*>(v.data), n);
}

Font parse_font(ByteView p, const std::string& where) {
    if (p.size < 0x200 + 0x18) throw std::runtime_error(where + ": Schriftchunk zu kurz");
    Font f;
    f.name = ascii(p.sub(0, 0x100));
    f.texture_name = ascii(p.sub(0x100, 0x100));
    // Korean.bin names its two text fonts "..._korean", Chinese.bin "..._chinese": they stand in for the fonts the
    // packages ask for (Speed.exe 1.4, one list of fonts per language, 0x6ee570 and 0x6ee5e0). The language file is
    // loaded before GLOBALA.BUN, so find_font meets them first.
    std::string_view asked = f.name;
    for (const std::string_view suffix : {"_korean", "_chinese"})
        if (asked.size() > suffix.size() && asked.substr(asked.size() - suffix.size()) == suffix)
            asked.remove_suffix(suffix.size());
    f.hash = feng_hash(asked);
    f.texture_hash = feng_hash(f.texture_name);
    const ByteView fntf = p.sub(0x200, p.size - 0x200);
    if (fntf.read<uint32_t>(0) != kFntfMagic) throw std::runtime_error(where + ": Schrift " + f.name + " ohne FNTF");
    const uint16_t count = fntf.read<uint16_t>(0x0a);
    const uint32_t flags = fntf.read<uint32_t>(0x0c);
    f.line_height = float(fntf.data[0x12]) + float(fntf.data[0x13]);
    const uint32_t table = fntf.read<uint32_t>(0x14);
    const size_t entry = (flags & kWideGlyphs) ? 16 : 12;
    if (entry != 16)
        throw std::runtime_error(where + ": Schrift " + f.name + " mit 12-Byte-Glyphen (nicht unterstützt)");
    for (uint16_t k = 0; k < count; ++k) {
        const ByteView e = fntf.sub(table + size_t(k) * entry, entry);
        Glyph g;
        g.code = e.read<uint16_t>(0);
        g.width = e.data[2];
        g.height = e.data[3];
        g.u = e.read<uint16_t>(4);
        g.v = e.read<uint16_t>(6);
        g.x_offset = static_cast<int8_t>(e.data[9]);
        g.y_offset = static_cast<int8_t>(e.data[10]);
        g.advance = e.read<int16_t>(14);
        f.glyphs.push_back(g);
    }
    std::sort(f.glyphs.begin(), f.glyphs.end(), [](const Glyph& a, const Glyph& b) { return a.code < b.code; });
    return f;
}

}  // namespace

const Glyph* Font::find(char16_t c) const {
    auto it = std::lower_bound(glyphs.begin(), glyphs.end(), c, [](const Glyph& g, char16_t v) { return g.code < v; });
    return it != glyphs.end() && it->code == c ? &*it : nullptr;
}

float Font::line_width(std::u16string_view line) const {
    float w = 0;
    for (char16_t c : line)
        if (const Glyph* g = find(c)) w += g->advance;
    return w;
}

std::vector<Font> load_fonts(const ChunkFile& file) {
    std::vector<Font> out;
    for (const Chunk& c : file.top_level())
        if (c.id == kFontDef) out.push_back(parse_font(c.payload, file.name()));
    return out;
}

const Font* find_font(const std::vector<Font>& fonts, uint32_t hash) {
    for (int pass = 0; pass < 2; ++pass) {
        for (const Font& f : fonts)
            if (f.hash == hash) return &f;
        if (hash == 0x9583aa1au)
            hash = 0x5b9d88b9u;  // Ersatztabelle Speed.exe 0x6f9490
        else
            break;
    }
    return nullptr;
}

}  // namespace nfsu::frontend
