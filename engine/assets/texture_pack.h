#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"

namespace nfsu {

enum class PixelFormat { A8R8G8B8, X8R8G8B8, DXT1, DXT3, DXT5 };

// Eine Textur mit allen Mip-Stufen hintereinander, fertig zum Hochladen.
// P8 (Palette) wird beim Laden zu A8R8G8B8 aufgelöst.
struct TextureImage {
    std::string name;
    std::string pack;
    uint32_t hash = 0;  // string_hash(name), Schlüssel für Solids
    uint16_t width = 0;
    uint16_t height = 0;
    uint8_t mip_count = 1;
    PixelFormat format = PixelFormat::A8R8G8B8;
    std::vector<uint8_t> pixels;
};

// Bytes einer Mip-Stufe (DXT: 4x4-Blöcke, sonst 4 Byte je Pixel nach dem Auflösen).
size_t mip_level_bytes(PixelFormat format, uint32_t width, uint32_t height);
size_t mip_chain_bytes(PixelFormat format, uint32_t width, uint32_t height, uint32_t mips);

// Liest alle Texturpakete (Chunk 0xb3300000) einer Datei.
// Layout: Caliko06 docs/re/assets.md Abschnitt "Textures", tools/re/tpk.py (Kopfkommentar).
// Mit only werden nur diese Hashes entpackt (Cars/<AUTO>/VINYLS.BIN hat Hunderte 512x512-Texturen, aufgelöst rund 1
// GB).
std::vector<TextureImage> load_texture_packs(const ChunkFile& file, const std::vector<uint32_t>* only = nullptr);

}  // namespace nfsu
