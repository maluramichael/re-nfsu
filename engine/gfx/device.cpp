#include "gfx/device.h"

#include <stdexcept>
#include <string>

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

void Device::resize(int width, int height) {
    params_.BackBufferWidth = static_cast<UINT>(width);
    params_.BackBufferHeight = static_cast<UINT>(height);
    if (FAILED(device_->Reset(&params_))) log_line("Reset nach Größenänderung fehlgeschlagen, später erneut");
}

}  // namespace nfsu
