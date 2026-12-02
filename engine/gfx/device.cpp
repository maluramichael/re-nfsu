#include "gfx/device.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/log.h"

namespace nfsu {

Device::Device(HWND window, int width, int height) {
    d3d_ = ComPtr<IDirect3D9>(Direct3DCreate9(D3D_SDK_VERSION));
    if (!d3d_) throw std::runtime_error("Direct3DCreate9 fehlgeschlagen (DirectX 9.0c installiert?)");

    D3DADAPTER_IDENTIFIER9 id = {};
    if (SUCCEEDED(d3d_->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id)))
        log_line("Grafik: %s (%s)", id.Description, id.Driver);

    params_.Windowed = TRUE;
    params_.SwapEffect = D3DSWAPEFFECT_DISCARD;
    params_.BackBufferFormat = D3DFMT_UNKNOWN;
    params_.BackBufferWidth = static_cast<UINT>(width);
    params_.BackBufferHeight = static_cast<UINT>(height);
    params_.EnableAutoDepthStencil = TRUE;
    params_.AutoDepthStencilFormat = D3DFMT_D24S8;
    params_.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    params_.hDeviceWindow = window;

    // Ohne D3DCREATE_FPU_PRESERVE stellt D3D die FPU auf 24 Bit, wie beim Original (Caliko06 rt.h-Kommentar).
    HRESULT hr = d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING,
                                    &params_, device_.put());
    if (FAILED(hr)) {
        params_.AutoDepthStencilFormat = D3DFMT_D16;
        hr = d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING,
                                &params_, device_.put());
    }
    if (FAILED(hr)) throw std::runtime_error("CreateDevice fehlgeschlagen, HRESULT " + std::to_string(hr));
    log_line("D3D9-Gerät %dx%d", width, height);
}

bool Device::try_restore() {
    const HRESULT state = device_->TestCooperativeLevel();
    if (state == D3D_OK) return true;
    if (state == D3DERR_DEVICELOST) return false;
    if (state == D3DERR_DEVICENOTRESET) return SUCCEEDED(device_->Reset(&params_));
    throw std::runtime_error("D3D9-Gerät unbrauchbar, HRESULT " + std::to_string(state));
}

bool Device::begin_frame(uint32_t clear_argb) {
    if (!try_restore()) return false;
    device_->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, clear_argb, 1.0f, 0);
    return SUCCEEDED(device_->BeginScene());
}

void Device::end_frame() {
    device_->EndScene();
    device_->Present(nullptr, nullptr, nullptr, nullptr);
}

bool Device::save_screenshot(const std::string& path) {
    ComPtr<IDirect3DSurface9> back, copy;
    if (FAILED(device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put()))) return false;
    D3DSURFACE_DESC desc;
    back->GetDesc(&desc);
    if (desc.Format != D3DFMT_X8R8G8B8 && desc.Format != D3DFMT_A8R8G8B8) return false;
    if (FAILED(device_->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, copy.put(),
                                                    nullptr)) ||
        FAILED(device_->GetRenderTargetData(back.get(), copy.get())))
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
        const uint8_t* src = static_cast<const uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch;
        uint8_t* dst = &bmp[54 + size_t(h - 1 - y) * row];  // BMP läuft von unten nach oben
        for (uint32_t x = 0; x < w; ++x) std::memcpy(dst + x * 3, src + x * 4, 3);
    }
    copy->UnlockRect();

    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(bmp.data(), 1, bmp.size(), f) == bmp.size();
    std::fclose(f);
    return ok;
}

void Device::resize(int width, int height) {
    params_.BackBufferWidth = static_cast<UINT>(width);
    params_.BackBufferHeight = static_cast<UINT>(height);
    if (FAILED(device_->Reset(&params_))) log_line("Reset nach Größenänderung fehlgeschlagen, später erneut");
}

}  // namespace nfsu
