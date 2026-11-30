#include "gfx/car_skin.h"

#include <algorithm>

namespace nfsu {
namespace {

bool usable(const TextureImage* t, uint16_t w, uint16_t h) {
    return t && t->format == PixelFormat::A8R8G8B8 && t->width == w && t->height == h &&
           t->pixels.size() >= size_t(w) * h * 4;
}

}  // namespace

uint32_t car_paint_argb(uint32_t red, uint32_t green, uint32_t blue, uint32_t gloss) {
    return ((gloss & 0xff) << 24) | ((red & 0xff) << 16) | ((green & 0xff) << 8) | (blue & 0xff);
}

TextureImage composite_car_skin(const std::string& name, uint32_t paint, const std::vector<SkinLayer>& layers,
                                uint16_t width, uint16_t height, uint8_t mip_count, size_t* skipped) {
    TextureImage skin;
    skin.name = name;
    skin.pack = "erzeugt";
    skin.format = PixelFormat::A8R8G8B8;
    skin.width = width;
    skin.height = height;
    skin.mip_count = std::max<uint8_t>(1, mip_count);
    skin.pixels.resize(mip_chain_bytes(skin.format, width, height, skin.mip_count));

    // Stufe 0: Grundfarbe (A8R8G8B8 liegt als B, G, R, A im Speicher).
    const size_t count = size_t(width) * height;
    uint8_t* p = skin.pixels.data();
    for (size_t i = 0; i < count; ++i) {
        p[i * 4 + 0] = uint8_t(paint);
        p[i * 4 + 1] = uint8_t(paint >> 8);
        p[i * 4 + 2] = uint8_t(paint >> 16);
        p[i * 4 + 3] = uint8_t(paint >> 24);
    }
    // Ebenen in der Reihenfolge von CompositeSkin (Haube/Spoiler, Vinyls, Türlinie).
    for (const SkinLayer& layer : layers) {
        if (!usable(layer.image, width, height) || !usable(layer.mask, width, height)) {
            if (skipped && (layer.image || layer.mask)) ++*skipped;
            continue;
        }
        const uint8_t* src = layer.image->pixels.data();
        const uint8_t* mask = layer.mask->pixels.data();
        for (size_t i = 0; i < count; ++i) {
            const uint32_t m = mask[i * 4];  // unteres Byte des Maskenpixels (0x5a8a50: *mask & 0xff)
            if (m == 0) continue;
            if (m >= 0x80) {
                for (int k = 0; k < 4; ++k) p[i * 4 + k] = src[i * 4 + k];
            } else {
                // 0x5a8640 mit zwei Farben: gewichtete Summe je Kanal, auf 255 begrenzt. Die Gewichte (m / 255 und
                // 1 - m / 255) sind aus dem verstümmelten Dekompilat nicht sicher abzulesen (vermutet).
                const float w = m / 255.0f;
                for (int k = 0; k < 4; ++k) {
                    const float v = src[i * 4 + k] * w + p[i * 4 + k] * (1.0f - w);
                    p[i * 4 + k] = uint8_t(std::min(255.0f, v));
                }
            }
        }
    }
    // Weitere Stufen: 2x2-Mittel (vermutet; das Spiel sperrt in 0x5a8a50 nur Stufe 0).
    size_t offset = 0;
    uint32_t w = width, h = height;
    for (uint8_t level = 1; level < skin.mip_count; ++level) {
        const uint8_t* src = skin.pixels.data() + offset;
        offset += mip_level_bytes(skin.format, w, h);
        const uint32_t nw = std::max(1u, w / 2), nh = std::max(1u, h / 2);
        uint8_t* dst = skin.pixels.data() + offset;
        for (uint32_t y = 0; y < nh; ++y)
            for (uint32_t x = 0; x < nw; ++x)
                for (int k = 0; k < 4; ++k) {
                    const uint32_t x0 = std::min(w - 1, x * 2), x1 = std::min(w - 1, x * 2 + 1);
                    const uint32_t y0 = std::min(h - 1, y * 2), y1 = std::min(h - 1, y * 2 + 1);
                    const uint32_t s = src[(y0 * w + x0) * 4 + k] + src[(y0 * w + x1) * 4 + k] +
                                       src[(y1 * w + x0) * 4 + k] + src[(y1 * w + x1) * 4 + k];
                    dst[(y * nw + x) * 4 + k] = uint8_t((s + 2) / 4);
                }
        w = nw;
        h = nh;
    }
    return skin;
}

}  // namespace nfsu
