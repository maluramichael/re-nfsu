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
    if (p.size < 0x200 + 0x1c) throw std::runtime_error(where + ": Schriftchunk zu kurz");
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
        g.pair_count = e.data[11];
        g.first_pair = e.read<uint16_t>(12);
        g.advance = e.read<int16_t>(14);
        f.glyphs.push_back(g);
    }
    if (const uint32_t kerning = fntf.read<uint32_t>(0x18); kerning != 0) {
        const int32_t pairs = fntf.read<int32_t>(kerning);
        for (int32_t k = 0; k < pairs; ++k) {
            const ByteView e = fntf.sub(kerning + 4 + size_t(k) * 4, 4);
            f.pairs.push_back({char16_t(e.read<uint16_t>(0)), static_cast<int8_t>(e.data[2])});
        }
    }
    std::sort(f.glyphs.begin(), f.glyphs.end(), [](const Glyph& a, const Glyph& b) { return a.code < b.code; });
    return f;
}

}  // namespace

const Glyph* Font::find(char16_t c) const {
    auto it = std::lower_bound(glyphs.begin(), glyphs.end(), c, [](const Glyph& g, char16_t v) { return g.code < v; });
    return it != glyphs.end() && it->code == c ? &*it : nullptr;
}

std::vector<Font::Placed> Font::place(std::u16string_view line) const {
    std::vector<Placed> out;
    out.reserve(line.size());
    float x = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        const Glyph* g = find(line[i]);
        if (!g) continue;
        // The amount of the pair is added before the glyph is drawn (0x4f4bed) and stays in the position.
        const size_t end = std::min(size_t(g->first_pair) + g->pair_count, pairs.size());
        for (size_t k = g->first_pair; i > 0 && k < end; ++k) {
            if (pairs[k].previous != line[i - 1]) continue;
            x += pairs[k].amount;
            break;
        }
        out.push_back({g, x});
        x += g->advance;
    }
    return out;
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
