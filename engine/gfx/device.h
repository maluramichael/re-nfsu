#pragma once
#include <d3d9.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "gfx/com_ptr.h"

namespace nfsu {

// Direct3D 9 gibt gerade kein Gerät her (Bildschirm im Ruhezustand, Rechner ohne GPU). Tests und nfsu_validate
// melden dann "übersprungen" (re-playbook HANDBUCH.md Abschnitt 22), jeder andere Fehler bleibt ein Fehler.
struct NoDeviceError : std::runtime_error {
    using std::runtime_error::runtime_error;
};
constexpr bool is_no_device(HRESULT hr) {
    return hr == D3DERR_NOTAVAILABLE || hr == D3DERR_DEVICELOST;
}
// Exitcode von nfsu_validate bei NoDeviceError. Nicht 3: damit endet auch abort().
constexpr int kExitNoDevice = 77;

// Was Device tut, wenn Direct3D 9 kein Gerät der Grafikkarte hergibt: Fail wirft NoDeviceError (Standard, Tests und
// Spieler), NullDevice nimmt ein Gerät ohne Rastern (unbeaufsichtigte Autopilot-Läufe bei gesperrtem Bildschirm).
enum class WithoutGpu { Fail, NullDevice };

// Direct3D-9-Gerät im Fenster. Ressourcen liegen in D3DPOOL_MANAGED und überstehen ein Reset.
class Device {
public:
    Device(HWND window, int width, int height, WithoutGpu without_gpu = WithoutGpu::Fail);

    IDirect3DDevice9* get() const { return device_.get(); }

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
    bool set_exclusive(const D3DDISPLAYMODE& mode);
    bool find_mode(int width, int height, D3DDISPLAYMODE& out) const;
    bool exclusive() const { return !params_.Windowed; }

    // Schreibt den aktuellen Bildpuffer als 24-Bit-BMP (nach end_frame aufrufen). false bei Fehler.
    bool save_screenshot(const std::string& path);
    // Der Bildpuffer als BGRA, Zeilen von oben nach unten. false bei Fehler.
    bool read_back_buffer(std::vector<uint8_t>& bgra);

    int width() const { return static_cast<int>(params_.BackBufferWidth); }
    int height() const { return static_cast<int>(params_.BackBufferHeight); }

private:
    bool try_restore();

    ComPtr<IDirect3D9> d3d_;
    ComPtr<IDirect3DDevice9> device_;
    D3DPRESENT_PARAMETERS params_ = {};
};

}  // namespace nfsu
