#include "gfx/device.h"

#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/file.h"
#include "core/log.h"

#if !NFSU_D3D9
#include "gfx/native_render.h"
#include "platform/gl_context.h"
#include "render/device.h"
#endif

namespace nfsu {
namespace {

#if NFSU_D3D9
// d3d9.dll zur Laufzeit laden statt gegen d3d9.lib zu linken (re-playbook HANDBUCH.md Abschnitt 3): Fehlt DirectX 9,
// startet die Exe trotzdem und sagt, was fehlt. Die DLL bleibt bis zum Ende des Prozesses geladen.
IDirect3D9* create_d3d9() {
    HMODULE dll = LoadLibraryA("d3d9.dll");
    if (!dll) throw std::runtime_error("d3d9.dll is missing: please install DirectX 9.0c");
    using Create = IDirect3D9*(WINAPI*)(UINT);
    // NOLINTNEXTLINE(bugprone-casting-through-void): Umweg über void* für GetProcAddress, sonst C4191
    const auto create = reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(dll, "Direct3DCreate9")));
    if (!create) throw std::runtime_error("d3d9.dll has no Direct3DCreate9: please install DirectX 9.0c");
    return create(D3D_SDK_VERSION);
}

// Gerät ohne Rastern (D3DDEVTYPE_NULLREF, Teil der normalen Laufzeit): nimmt alle Aufrufe an und zeichnet nichts. Bei
// gesperrtem Bildschirm oder im Ruhezustand gibt Direct3D 9 kein HAL-Gerät her (D3DERR_NOTAVAILABLE), unbeaufsichtigte
// Läufe kämen nicht einmal bis zum ersten Bild. WARP gibt es für Direct3D 9 nicht (d3d10warp.dll hat kein
// D3D9GetSWInfo). NFSU_SOFTWARE_DEVICE=1 (nur zum Prüfen, kein Schalter) nimmt es auch bei verfügbarer Grafik.
HRESULT create_null_device(IDirect3D9& d3d, HWND window, D3DPRESENT_PARAMETERS& params, IDirect3DDevice9** out) {
    HRESULT hr = d3d.CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_NULLREF, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING,
                                  &params, out);
    if (FAILED(hr)) {
        params.AutoDepthStencilFormat = D3DFMT_D16;
        hr = d3d.CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_NULLREF, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING,
                              &params, out);
    }
    return hr;
}
#endif

}  // namespace

#if NFSU_D3D9
Device::Device(HWND window, int width, int height, WithoutGpu without_gpu) : width_(width), height_(height) {
    d3d_ = ComPtr<IDirect3D9>(create_d3d9());
    if (!d3d_) throw std::runtime_error("Direct3DCreate9 failed (is DirectX 9.0c installed?)");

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
    const bool null_ok = without_gpu == WithoutGpu::NullDevice;
    const bool force_software = null_ok && std::getenv("NFSU_SOFTWARE_DEVICE") != nullptr;
    HRESULT hr = force_software ? D3DERR_NOTAVAILABLE
                                : d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
                                                     D3DCREATE_HARDWARE_VERTEXPROCESSING, &params_, device_.put());
    if (FAILED(hr) && !force_software) {
        params_.AutoDepthStencilFormat = D3DFMT_D16;
        hr = d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING,
                                &params_, device_.put());
    }
    if (FAILED(hr) && is_no_device(hr) && null_ok) {
        const long refused = static_cast<long>(hr);
        params_.AutoDepthStencilFormat = D3DFMT_D24S8;
        hr = create_null_device(*d3d_.get(), window, params_, device_.put());
        if (SUCCEEDED(hr))
            log_line("Grafik: kein Gerät der Grafikkarte (HRESULT %ld), Gerät ohne Rastern (NULLREF)", refused);
    }
    if (FAILED(hr)) {
        const std::string what = "CreateDevice fehlgeschlagen, HRESULT " + std::to_string(hr);
        if (is_no_device(hr)) throw NoDeviceError(what);
        throw std::runtime_error(what);
    }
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

void Device::end_frame(bool present) {
    device_->EndScene();
    if (present) device_->Present(nullptr, nullptr, nullptr, nullptr);
}

bool Device::read_back_buffer(std::vector<uint8_t>& bgra) {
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
    const size_t row = size_t(desc.Width) * 4;
    bgra.resize(row * desc.Height);
    for (UINT y = 0; y < desc.Height; ++y)
        std::memcpy(&bgra[y * row], static_cast<const uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch, row);
    copy->UnlockRect();
    return true;
}

bool Device::save_screenshot(const std::string& path) {
    std::vector<uint8_t> bgra;
    if (!read_back_buffer(bgra)) return false;
    const uint32_t w = uint32_t(width()), h = uint32_t(height()), row = (w * 3 + 3) & ~3u;
    if (bgra.size() != size_t(w) * h * 4) return false;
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
        const uint8_t* src = &bgra[size_t(y) * w * 4];
        uint8_t* dst = &bmp[54 + size_t(h - 1 - y) * row];
        for (uint32_t x = 0; x < w; ++x) std::memcpy(dst + x * 3, src + x * 4, 3);
    }
    return write_file(path, bmp.data(), bmp.size());
}

void Device::resize(int width, int height) {
    if (exclusive()) return;
    params_.BackBufferWidth = static_cast<UINT>(width);
    params_.BackBufferHeight = static_cast<UINT>(height);
    if (FAILED(device_->Reset(&params_))) log_line("Reset nach Größenänderung fehlgeschlagen, später erneut");
}

bool Device::set_windowed(int width, int height) {
    params_.Windowed = TRUE;
    params_.BackBufferFormat = D3DFMT_UNKNOWN;
    params_.FullScreen_RefreshRateInHz = 0;
    params_.BackBufferWidth = static_cast<UINT>(width);
    params_.BackBufferHeight = static_cast<UINT>(height);
    const HRESULT hr = device_->Reset(&params_);
    if (FAILED(hr)) log_line("Reset ins Fenster %dx%d fehlgeschlagen, HRESULT %ld", width, height, long(hr));
    if (SUCCEEDED(hr)) {
        exclusive_ = false;
        width_ = width;
        height_ = height;
    }
    return SUCCEEDED(hr);
}

bool Device::find_mode(int width, int height, DisplayMode& out) const {
    const UINT n = d3d_->GetAdapterModeCount(D3DADAPTER_DEFAULT, D3DFMT_X8R8G8B8);
    bool found = false;
    long best = 0;
    for (UINT i = 0; i < n; ++i) {
        D3DDISPLAYMODE m;
        if (FAILED(d3d_->EnumAdapterModes(D3DADAPTER_DEFAULT, D3DFMT_X8R8G8B8, i, &m))) continue;
        // Nächster Modus nach Größe, bei Gleichstand die höchste Bildwiederholrate (wie re-sacredgold choose_mode).
        const long cost = labs(long(m.Width) - width) + labs(long(m.Height) - height);
        if (!found || cost < best || (cost == best && m.RefreshRate > out.RefreshRate)) {
            out = m;
            best = cost;
            found = true;
        }
    }
    return found;
}

bool Device::set_exclusive(const DisplayMode& mode) {
    const D3DPRESENT_PARAMETERS old = params_;
    params_.Windowed = FALSE;
    params_.BackBufferFormat = D3DFMT_X8R8G8B8;
    params_.BackBufferWidth = mode.Width;
    params_.BackBufferHeight = mode.Height;
    params_.FullScreen_RefreshRateInHz = mode.RefreshRate;
    const HRESULT hr = device_->Reset(&params_);
    if (SUCCEEDED(hr)) {
        exclusive_ = true;
        width_ = int(mode.Width);
        height_ = int(mode.Height);
        return true;
    }
    log_line("Vollbild %ux%u %u Hz abgelehnt, HRESULT %ld", mode.Width, mode.Height, mode.RefreshRate, long(hr));
    params_ = old;
    params_.Windowed = TRUE;
    params_.BackBufferFormat = D3DFMT_UNKNOWN;
    params_.FullScreen_RefreshRateInHz = 0;
    device_->Reset(&params_);
    return false;
}
#else
Device::Device(HWND window, int width, int height, WithoutGpu without_gpu) : width_(width), height_(height) {
    context_ = platform::gl_create_context(window);
    const bool null_ok = without_gpu == WithoutGpu::NullDevice;
    if (!context_) {
        if (!null_ok) throw NoDeviceError("Kein OpenGL-4.1-Core-Kontext verfuegbar");
        log_line("Grafik: kein OpenGL-Kontext, Gerät ohne Rastern");
    }
    try {
        device_ = render::create_device(null_ok && !context_);
        device_->resize(width_, height_);
    } catch (...) {
        // constructor failed: the destructor will not run, release the GL context and device resources here
        if (device_) {
            gfx::notify_device_destroyed(device_.get());
            device_.reset();
        }
        if (context_) {
            platform::gl_destroy_context(context_);
            context_ = nullptr;
        }
        throw;
    }
}

Device::~Device() {
    if (device_) gfx::notify_device_destroyed(device_.get());
    device_.reset();
    if (context_) platform::gl_destroy_context(context_);
}

bool Device::begin_frame(uint32_t clear_argb) {
    return device_->begin_frame(clear_argb);
}

void Device::end_frame(bool present) {
    device_->end_frame(present);
}

void Device::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    width_ = width;
    height_ = height;
    device_->resize(width, height);
}

bool Device::set_windowed(int width, int height) {
    exclusive_ = false;
    resize(width, height);
    return true;
}

bool Device::find_mode(int, int, DisplayMode&) const {
    return false;
}

bool Device::set_exclusive(const DisplayMode&) {
    return false;
}

bool Device::read_back_buffer(std::vector<uint8_t>& bgra) {
    return device_->read_back_buffer(bgra);
}

bool Device::save_screenshot(const std::string& path) {
    return device_->save_screenshot(path);
}
#endif

}  // namespace nfsu
