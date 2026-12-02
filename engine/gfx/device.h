#pragma once
#include <d3d9.h>

#include <cstdint>
#include <string>

#include "gfx/com_ptr.h"

namespace nfsu {

// Direct3D-9-Gerät im Fenster. Ressourcen liegen in D3DPOOL_MANAGED und überstehen ein Reset.
class Device {
public:
    Device(HWND window, int width, int height);

    IDirect3DDevice9* get() const { return device_.get(); }

    // false, wenn das Gerät gerade verloren ist und dieses Bild ausfallen muss.
    bool begin_frame(uint32_t clear_argb);
    void end_frame();
    void resize(int width, int height);

    // Schreibt den aktuellen Bildpuffer als 24-Bit-BMP (nach end_frame aufrufen). false bei Fehler.
    bool save_screenshot(const std::string& path);

    int width() const { return static_cast<int>(params_.BackBufferWidth); }
    int height() const { return static_cast<int>(params_.BackBufferHeight); }

private:
    bool try_restore();

    ComPtr<IDirect3D9> d3d_;
    ComPtr<IDirect3DDevice9> device_;
    D3DPRESENT_PARAMETERS params_ = {};
};

}  // namespace nfsu
