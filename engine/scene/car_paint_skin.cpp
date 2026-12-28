#include "scene/car_paint_skin.h"

#include <utility>

#include "assets/chunk.h"
#include "core/file.h"
#include "core/hash.h"
#include "gfx/car_skin.h"

namespace nfsu {
namespace {

// Vinyls liegen in Cars/<AUTO>/VINYLS.BIN; nur die gebrauchten werden entpackt.
std::vector<TextureImage> load_vinyls(const std::string& file, const std::vector<CarVinylLayer>& vinyls) {
    if (vinyls.empty() || !file_exists(file)) return {};
    std::vector<uint32_t> wanted;
    for (const CarVinylLayer& v : vinyls) {
        wanted.push_back(string_hash(v.texture));
        wanted.push_back(string_hash(v.texture + "_MASK"));
    }
    std::vector<TextureImage> textures = load_texture_packs(ChunkFile::load(file), &wanted);
    // VINYLS.BIN (alle Records P8) speichert die Palette als B G R A, anders als die übrigen Pakete: den Tausch von
    // load_texture_packs zurücknehmen. Gefolgert aus den Daten und aus der Gewichtung im Mischer 0x5a8a50; sonst wirkt
    // die erste Vinylfarbe nicht (einfarbige Vinyls sind rein rot gemalt) und die Logos tauschen Rot und Blau.
    for (TextureImage& t : textures)
        if (t.format == PixelFormat::A8R8G8B8)
            for (size_t i = 0; i + 3 < t.pixels.size(); i += 4) std::swap(t.pixels[i], t.pixels[i + 2]);
    return textures;
}

const TextureImage* find_vinyl(const std::vector<TextureImage>& list, const std::string& name) {
    const uint32_t hash = string_hash(name);
    for (const TextureImage& t : list)
        if (t.hash == hash) return &t;
    return nullptr;
}

}  // namespace

uint32_t car_part_argb(const CarPart& p) {
    return car_paint_argb(p.attribute_or(car_attr::Red, 128), p.attribute_or(car_attr::Green, 128),
                          p.attribute_or(car_attr::Blue, 128), p.attribute_or(string_hash("GLOSS"), 0));
}

const char* door_line_suffix(const CarPart* wide_body, const CarPart* front_bumper, const CarPart* rear_bumper,
                             const CarPart* body) {
    if (wide_body) return "_DOORLINE_WIDEBODY";
    for (const CarPart* p : {front_bumper, rear_bumper, body})
        if (p && p->level != 0) return "_DOORLINE_KIT";
    return "_DOORLINE";
}

TextureImage build_car_skin(const CarSkinSources& s, std::vector<std::string>& problems) {
    const std::vector<TextureImage> vinyl_textures = load_vinyls(s.vinyl_file, *s.vinyls);
    std::vector<SkinLayer> layers;
    for (const CarVinylLayer& v : *s.vinyls) {
        SkinLayer layer;
        layer.image = find_vinyl(vinyl_textures, v.texture);
        layer.mask = find_vinyl(vinyl_textures, v.texture + "_MASK");
        if (!layer.image || !layer.mask) {
            problems.push_back(v.texture + ": Vinyl oder Maske fehlt");
            continue;
        }
        layer.remap = v.remap;
        // Leere Farbplätze: reines Rot, Grün, Blau ohne Alpha (0x5aa1a7: 0xff << 8 * k vor dem Umsortieren).
        for (size_t c = 0; c < layer.colours.size(); ++c)
            layer.colours[c] = v.colours[c] ? car_part_argb(*v.colours[c]) : 0x00ff0000u >> (8 * c);
        layers.push_back(layer);
    }
    SkinLayer line;
    line.image = s.door_line;
    line.mask = s.door_line_mask;
    layers.push_back(line);
    // Größe der Haut: wie die Türlinie (GetTempCarSkinTextures 0x5aa2d0 nicht gelesen), sonst 512.
    const uint16_t w = s.door_line ? s.door_line->width : 512, h = s.door_line ? s.door_line->height : 512;
    const uint8_t mips = s.door_line ? s.door_line->mip_count : 1;
    size_t skipped = 0;
    TextureImage skin = composite_car_skin(s.name, car_part_argb(*s.paint), layers, w, h, mips, &skipped);
    skin.hash = string_hash(s.name);
    if (skipped) problems.push_back(s.name + ": Ebene ohne passende Maske übersprungen");
    // Teilefarben in ihre Blöcke, ohne Wahl die Grundfarbe (CompositeSkin 0x5a9ce0).
    if (s.block_pattern) {
        std::array<uint32_t, 4> blocks{};
        for (size_t c = 0; c < blocks.size(); ++c)
            blocks[c] = car_part_argb(s.block_colours[c] ? *s.block_colours[c] : *s.paint);
        paint_skin_blocks(skin, *s.block_pattern, blocks);
    }
    return skin;
}

}  // namespace nfsu
