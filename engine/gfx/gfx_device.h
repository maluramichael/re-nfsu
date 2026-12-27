#pragma once
// Short names of the renderer for the game.
#include <cstdint>

#include "render/device.h"

namespace nfsu {
using GfxDevice = render::Device;
using GfxTexture = render::Texture;
using GfxCubeTexture = render::CubeTexture;
inline void texture_size(GfxTexture* texture, uint32_t& width, uint32_t& height) {
    width = texture ? texture->width(0) : 0;
    height = texture ? texture->height(0) : 0;
}
}  // namespace nfsu
