#pragma once
#include <cstdint>

namespace nfsu {

using Color = uint32_t;

constexpr Color color_argb(uint32_t a, uint32_t r, uint32_t g, uint32_t b) {
    return ((a & 0xffu) << 24) | ((r & 0xffu) << 16) | ((g & 0xffu) << 8) | (b & 0xffu);
}

constexpr Color color_xrgb(uint32_t r, uint32_t g, uint32_t b) {
    return color_argb(0xff, r, g, b);
}

}  // namespace nfsu
