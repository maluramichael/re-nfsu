#include "world_effects_shots.h"

#include <cstring>
#include <vector>

#include "core/file.h"
#include "gfx/com_ptr.h"
#include "gfx/device.h"
#include "platform/os.h"

namespace nfsu::test {

// Schreibt eine Zieltextur (A8R8G8B8) als 24-Bit-BMP.
bool save_texture(Device& device, GfxTexture* tex, const std::string& path) {
    if (!tex) return false;
    IDirect3DDevice9* d3d = device.get();
    ComPtr<IDirect3DSurface9> src, copy;
    if (FAILED(tex->GetSurfaceLevel(0, src.put()))) return false;
    D3DSURFACE_DESC desc;
    src->GetDesc(&desc);
    if (FAILED(d3d->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, copy.put(),
                                                nullptr)) ||
        FAILED(d3d->GetRenderTargetData(src.get(), copy.get())))
        return false;
    D3DLOCKED_RECT lr;
    if (FAILED(copy->LockRect(&lr, nullptr, D3DLOCK_READONLY))) return false;
    const uint32_t w = desc.Width, h = desc.Height, row = (w * 3 + 3) & ~3u;
    std::vector<uint8_t> bmp(54 + size_t(row) * h);
    auto put32 = [&](size_t at, uint32_t v) { std::memcpy(&bmp[at], &v, 4); };
    bmp[0] = 'B';
    bmp[1] = 'M';
    put32(2, uint32_t(bmp.size()));
    put32(10, 54);
    put32(14, 40);
    put32(18, w);
    put32(22, h);
    bmp[26] = 1;
    bmp[28] = 24;
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* s = static_cast<const uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch;
        uint8_t* d = &bmp[54 + size_t(h - 1 - y) * row];
        for (uint32_t x = 0; x < w; ++x) std::memcpy(d + x * 3, s + x * 4, 3);
    }
    copy->UnlockRect();
    return write_file(path, bmp.data(), bmp.size());
}

}  // namespace nfsu::test
