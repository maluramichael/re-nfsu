#include "offscreen.h"

#include <cstring>
#include <stdexcept>
#include <string>

#include "gfx/com_ptr.h"

namespace nfsu::validate {
namespace {
constexpr char kClassName[] = "nfsu_validate_hidden";
}

double Image::coverage(uint32_t background_rgb) const {
    if (rgb.empty()) return 0;
    const uint8_t r = uint8_t(background_rgb >> 16), g = uint8_t(background_rgb >> 8), b = uint8_t(background_rgb);
    size_t drawn = 0;
    for (size_t i = 0; i + 2 < rgb.size(); i += 3)
        if (rgb[i] != r || rgb[i + 1] != g || rgb[i + 2] != b) ++drawn;
    // NOLINTNEXTLINE(bugprone-integer-division): Pixelzahl, die Größe ist ein Vielfaches von 3
    return 100.0 * double(drawn) / double(rgb.size() / 3);
}

HiddenWindow::HiddenWindow(int width, int height) {
    HINSTANCE inst = GetModuleHandleA(nullptr);
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = inst;
    wc.lpszClassName = kClassName;
    RegisterClassExA(&wc);  // zweiter Aufruf scheitert harmlos, die Klasse besteht dann schon
    // Nie gezeigt: D3D9 zeichnet im Fenstermodus auch in ein unsichtbares Fenster.
    hwnd_ = CreateWindowExA(0, kClassName, "nfsu_validate", WS_OVERLAPPEDWINDOW, 0, 0, width, height, nullptr, nullptr,
                            inst, nullptr);
    if (!hwnd_) throw std::runtime_error("verstecktes Fenster nicht anlegbar");
}

HiddenWindow::~HiddenWindow() {
    if (hwnd_) DestroyWindow(hwnd_);
}

Offscreen::Offscreen(int width, int height)
    : width_(width),
      height_(height),
      window_(width, height),
      device_(std::make_unique<Device>(window_.handle(), width, height)) {}

bool Offscreen::begin(uint32_t clear_rgb) {
    IDirect3DDevice9* d = d3d();
    if (d->TestCooperativeLevel() != D3D_OK) return false;
    d->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER,
             D3DCOLOR_XRGB((clear_rgb >> 16) & 0xff, (clear_rgb >> 8) & 0xff, clear_rgb & 0xff), 1.0f, 0);
    return SUCCEEDED(d->BeginScene());
}

void Offscreen::end() {
    d3d()->EndScene();
}

Image Offscreen::capture() {
    IDirect3DDevice9* d = d3d();
    ComPtr<IDirect3DSurface9> back, copy;
    if (FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put())))
        throw std::runtime_error("GetBackBuffer fehlgeschlagen");
    D3DSURFACE_DESC desc;
    back->GetDesc(&desc);
    if (desc.Format != D3DFMT_X8R8G8B8 && desc.Format != D3DFMT_A8R8G8B8)
        throw std::runtime_error("Bildpufferformat " + std::to_string(desc.Format) +
                                 " nicht unterstützt (erwartet X8R8G8B8)");
    if (FAILED(d->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, copy.put(),
                                              nullptr)))
        throw std::runtime_error("Kopierfläche nicht anlegbar");
    if (FAILED(d->GetRenderTargetData(back.get(), copy.get())))
        throw std::runtime_error("GetRenderTargetData fehlgeschlagen");
    D3DLOCKED_RECT lr;
    if (FAILED(copy->LockRect(&lr, nullptr, D3DLOCK_READONLY))) throw std::runtime_error("Kopierfläche nicht sperrbar");

    Image img;
    img.width = desc.Width;
    img.height = desc.Height;
    img.rgb.resize(size_t(desc.Width) * desc.Height * 3);
    for (uint32_t y = 0; y < desc.Height; ++y) {
        const uint8_t* src = static_cast<const uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch;
        uint8_t* dst = img.rgb.data() + size_t(y) * desc.Width * 3;
        for (uint32_t x = 0; x < desc.Width; ++x) {  // Speicher ist B, G, R, X
            dst[x * 3 + 0] = src[x * 4 + 2];
            dst[x * 3 + 1] = src[x * 4 + 1];
            dst[x * 3 + 2] = src[x * 4 + 0];
        }
    }
    copy->UnlockRect();
    return img;
}

}  // namespace nfsu::validate
