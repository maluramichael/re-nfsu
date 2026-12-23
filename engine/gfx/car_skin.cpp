#include "gfx/car_skin.h"

#include <algorithm>

namespace nfsu {
namespace {

bool usable(const TextureImage* t, uint16_t w, uint16_t h) {
    return t && t->format == PixelFormat::A8R8G8B8 && t->width == w && t->height == h &&
           t->pixels.size() >= size_t(w) * h * 4;
}

// Gewichtete Summe wie 0x5a8640, Pixel als B, G, R, A: Anteile bis 1/255 zählen nicht, jeder Beitrag wird für sich
// abgeschnitten, die Summe auf 255 begrenzt. Beim Farbauszug nimmt Alpha den größten Beitrag statt der Summe.
void blend(const uint32_t* colours, const float* weights, int count, bool max_alpha, uint8_t out[4]) {
    int sum[4] = {};
    for (int i = 0; i < count; ++i) {
        if (!(weights[i] > 1.0f / 255.0f)) continue;
        for (int k = 0; k < 4; ++k) {
            const int v = static_cast<int>(((colours[i] >> (8 * k)) & 0xff) * weights[i]);
            sum[k] = k == 3 && max_alpha ? std::max(sum[k], v) : sum[k] + v;
        }
    }
    for (int k = 0; k < 4; ++k) out[k] = uint8_t(std::min(255, sum[k]));
}

uint32_t argb_at(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

}  // namespace

uint32_t car_paint_argb(uint32_t red, uint32_t green, uint32_t blue, uint32_t gloss) {
    return ((gloss & 0xff) << 24) | ((red & 0xff) << 16) | ((green & 0xff) << 8) | (blue & 0xff);
}

void paint_skin_blocks(TextureImage& skin, const TextureImage& pattern, const std::array<uint32_t, 4>& colours) {
    static const uint32_t kMagic[4] = {0xbfff0000u, 0xbf00ff00u, 0xbf0000ffu, 0xbfff00ffu};
    if (!usable(&pattern, pattern.width, pattern.height) || !pattern.width || !pattern.height) return;
    for (uint32_t y = 0; y < pattern.height; ++y) {
        for (uint32_t x = 0; x < pattern.width; ++x) {
            const uint32_t value = argb_at(pattern.pixels.data() + (size_t(y) * pattern.width + x) * 4);
            int block = -1;
            for (int i = 0; i < 4; ++i)
                if (value == kMagic[i]) block = i;
            if (block < 0) continue;
            // Gleiche Stelle in der Haut, auch wenn sie eine andere Größe hat, und in jeder Stufe.
            size_t offset = 0;
            uint32_t w = skin.width, h = skin.height;
            for (uint8_t level = 0; level < skin.mip_count; ++level) {
                const uint32_t tx = uint32_t(uint64_t(x) * w / pattern.width);
                const uint32_t ty = uint32_t(uint64_t(y) * h / pattern.height);
                uint8_t* p = skin.pixels.data() + offset + (size_t(ty) * w + tx) * 4;
                for (int k = 0; k < 4; ++k) p[k] = uint8_t(colours[size_t(block)] >> (8 * k));
                offset += mip_level_bytes(skin.format, w, h);
                w = std::max(1u, w / 2);
                h = std::max(1u, h / 2);
            }
        }
    }
}

TextureImage composite_wheel_texture(const std::string& name, const TextureImage& wheel, const TextureImage& mask,
                                     uint32_t colour) {
    TextureImage out;
    if (!usable(&wheel, wheel.width, wheel.height) || !usable(&mask, wheel.width, wheel.height)) return out;
    out = wheel;
    out.name = name;
    out.pack = "erzeugt";
    // Alle Stufen der Radtextur; die Maske zählt an der entsprechenden Stelle ihrer Stufe 0.
    size_t offset = 0;
    uint32_t w = wheel.width, h = wheel.height;
    for (uint8_t level = 0; level < std::max<uint8_t>(1, wheel.mip_count); ++level) {
        if (offset + size_t(w) * h * 4 > out.pixels.size()) break;
        for (uint32_t y = 0; y < h; ++y) {
            for (uint32_t x = 0; x < w; ++x) {
                const size_t at =
                    size_t(uint64_t(y) * wheel.height / h) * wheel.width + size_t(uint64_t(x) * wheel.width / w);
                const float share = float(mask.pixels[at * 4] >> 4) / 15.0f;
                if (share <= 0) continue;
                uint8_t* p = out.pixels.data() + offset + (size_t(y) * w + x) * 4;
                for (int k = 0; k < 3; ++k) {
                    const int base = p[k];
                    const int tinted = int(((colour >> (8 * k)) & 0xff) / 255.0f * float(base));
                    p[k] = uint8_t(std::min(255, int(float(base) * (1.0f - share)) + int(float(tinted) * share)));
                }
            }
        }
        offset += mip_level_bytes(out.format, w, h);
        w = std::max(1u, w / 2);
        h = std::max(1u, h / 2);
    }
    return out;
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
            uint8_t colour[4] = {src[i * 4 + 0], src[i * 4 + 1], src[i * 4 + 2], src[i * 4 + 3]};
            if (layer.remap) {
                const float share[3] = {colour[2] / 255.0f, colour[1] / 255.0f, colour[0] / 255.0f};  // R, G, B
                blend(layer.colours.data(), share, 3, true, colour);
            }
            if (m < 0x80) {
                const uint32_t both[2] = {argb_at(colour), argb_at(p + i * 4)};
                const float w = std::min(1.0f, float(m) / 128.0f);
                const float weights[2] = {w, 1.0f - w};
                blend(both, weights, 2, false, colour);
            }
            for (int k = 0; k < 4; ++k) p[i * 4 + k] = colour[k];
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
