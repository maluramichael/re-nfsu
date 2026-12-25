#pragma once
// Game-side aliases for the graphics device and textures. NFSU_D3D9 uses Direct3D 9 types; the native renderer
// (OPENGL) uses the backend-neutral interfaces from engine/render/, on every platform.
#include <cstdint>
#if NFSU_D3D9
#include <d3d9.h>
namespace nfsu {
using GfxDevice = IDirect3DDevice9;
using GfxTexture = IDirect3DTexture9;
using GfxCubeTexture = IDirect3DCubeTexture9;
inline void texture_size(GfxTexture* texture, uint32_t& width, uint32_t& height) {
    D3DSURFACE_DESC desc{};
    if (texture && SUCCEEDED(texture->GetLevelDesc(0, &desc))) {
        width = desc.Width;
        height = desc.Height;
    } else {
        width = height = 0;
    }
}
}  // namespace nfsu
#else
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
#endif
