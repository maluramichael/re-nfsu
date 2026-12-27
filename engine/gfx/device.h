#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "gfx/gfx_device.h"
#include "platform/os.h"
#if NFSU_D3D9
#include <d3d9.h>
#include "gfx/com_ptr.h"
#else
#include <memory>
#endif

namespace nfsu {

// Direct3D 9 gibt gerade kein Gerät her (Bildschirm im Ruhezustand, Rechner ohne GPU). Tests und nfsu_validate
// melden dann "übersprungen" (re-playbook HANDBUCH.md Abschnitt 22), jeder andere Fehler bleibt ein Fehler.
struct NoDeviceError : std::runtime_error {
    using std::runtime_error::runtime_error;
};
#if NFSU_D3D9
constexpr bool is_no_device(HRESULT hr) {
    return hr == D3DERR_NOTAVAILABLE || hr == D3DERR_DEVICELOST;
}
using DisplayMode = D3DDISPLAYMODE;
#else
using DisplayMode = struct DisplayModeData {
    // NOLINTBEGIN(readability-identifier-naming): the names of D3DDISPLAYMODE, callers are the same on Windows
    unsigned int Width = 0;
    unsigned int Height = 0;
    unsigned int RefreshRate = 0;
    // NOLINTEND(readability-identifier-naming)
};
#endif
// Exitcode von nfsu_validate bei NoDeviceError. Nicht 3: damit endet auch abort().
constexpr int kExitNoDevice = 77;

// Was Device tut, wenn Direct3D 9 kein Gerät der Grafikkarte hergibt: Fail wirft NoDeviceError (Standard, Tests und
// Spieler), NullDevice nimmt ein Gerät ohne Rastern (unbeaufsichtigte Autopilot-Läufe bei gesperrtem Bildschirm).
enum class WithoutGpu { Fail, NullDevice };

// Direct3D-9-Gerät im Fenster. Ressourcen liegen in D3DPOOL_MANAGED und überstehen ein Reset.
// Auf macOS und Linux steckt dahinter das native Render-Gerät (engine/render/), die Oberfläche bleibt gleich.
class Device {
public:
#if NFSU_D3D9
    Device(HWND window, int width, int height, WithoutGpu without_gpu = WithoutGpu::Fail);
    IDirect3DDevice9* get() const { return device_.get(); }
#else
    Device(HWND window, int width, int height, WithoutGpu without_gpu = WithoutGpu::Fail);
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    Device(Device&&) = delete;
    Device& operator=(Device&&) = delete;
    GfxDevice* get() const { return device_.get(); }
#endif

    // false, wenn das Gerät gerade verloren ist und dieses Bild ausfallen muss.
    bool begin_frame(uint32_t clear_argb);
    // present false: nur die Szene schließen (Aufnahme: kein Warten auf VSync, Bildpuffer bleibt gültig).
    void end_frame(bool present = true);
    // Fenster und randlos: Bildpuffer folgt der Zeichenfläche. Im exklusiven Vollbild ohne Wirkung.
    void resize(int width, int height);

    // Fenstermodus des Geräts (app/display.cpp). Vorher müssen alle D3DPOOL_DEFAULT-Ressourcen frei sein.
    // set_windowed: Fenster oder randlos, Bildpuffer width x height. set_exclusive: echter Vollbildmodus, der
    // nächste vorhandene in X8R8G8B8 (find_mode). false: Reset abgelehnt, das Gerät ist dann wieder im Fenster.
    bool set_windowed(int width, int height);
    bool set_exclusive(const DisplayMode& mode);
    bool find_mode(int width, int height, DisplayMode& out) const;
    bool exclusive() const { return exclusive_; }

    // Schreibt den aktuellen Bildpuffer als 24-Bit-BMP (nach end_frame aufrufen). false bei Fehler.
    bool save_screenshot(const std::string& path);
    // Der Bildpuffer als BGRA, Zeilen von oben nach unten. false bei Fehler.
    bool read_back_buffer(std::vector<uint8_t>& bgra);

    int width() const { return width_; }
    int height() const { return height_; }

private:
#if NFSU_D3D9
    bool try_restore();

    ComPtr<IDirect3D9> d3d_;
    ComPtr<IDirect3DDevice9> device_;
    D3DPRESENT_PARAMETERS params_ = {};
    int width_ = 0;
    int height_ = 0;
    bool exclusive_ = false;
#else
    std::unique_ptr<GfxDevice> device_;
    void* context_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool exclusive_ = false;
#endif
};

}  // namespace nfsu
