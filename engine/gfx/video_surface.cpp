#include "gfx/video_surface.h"

#include <cstring>
#include <stdexcept>

namespace nfsu {

VideoSurface::VideoSurface(IDirect3DDevice9* device, int width, int height) : device_(device) {
    if (FAILED(device->CreateTexture(UINT(width), UINT(height), 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, texture_.put(),
                                     nullptr)))
        throw std::runtime_error("Videotextur nicht anlegbar");
}

bool VideoSurface::lock(uint8_t*& pixels, int& pitch) {
    D3DLOCKED_RECT r;
    if (FAILED(texture_->LockRect(0, &r, nullptr, 0))) return false;
    pixels = static_cast<uint8_t*>(r.pBits);
    pitch = r.Pitch;
    return true;
}

void VideoSurface::unlock() {
    texture_->UnlockRect(0);
}

bool VideoSurface::upload(const uint32_t* pixels, int width, int height) {
    uint8_t* target = nullptr;
    int pitch = 0;
    if (!lock(target, pitch)) return false;
    const auto row = size_t(width);
    for (int y = 0; y < height; ++y)
        std::memcpy(target + ptrdiff_t(y) * pitch, pixels + size_t(y) * row, row * sizeof(uint32_t));
    unlock();
    return true;
}

void VideoSurface::draw(const ScreenRect& target, float u0) {
    struct Vertex {
        float x, y, z, rhw, u, v;
    };
    // -0,5: Texel- auf Pixelmitten (Direct3D 9).
    const float x0 = target.x - 0.5f, y0 = target.y - 0.5f, x1 = x0 + target.w, y1 = y0 + target.h;
    const Vertex quad[4] = {{x0, y0, 0, 1, u0, 0}, {x1, y0, 0, 1, 1, 0}, {x0, y1, 0, 1, u0, 1}, {x1, y1, 0, 1, 1, 1}};

    device_->SetVertexShader(nullptr);
    device_->SetPixelShader(nullptr);
    device_->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    device_->SetRenderState(D3DRS_LIGHTING, FALSE);
    device_->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device_->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    device_->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device_->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    device_->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    device_->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    device_->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    device_->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    device_->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    device_->SetTexture(0, texture_.get());
    device_->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    device_->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
    device_->SetTexture(0, nullptr);
}

}  // namespace nfsu
