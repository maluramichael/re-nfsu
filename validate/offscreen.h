#pragma once
// D3D9 ohne sichtbares Fenster: verstecktes Fenster als Geräteträger, Zeichnen in den Bildpuffer ohne Present,
// danach Auslesen über GetRenderTargetData. Kein Vsync, kein Fokus, mehrere Instanzen stören sich nicht.
#include <windows.h>

#include <cstdint>
#include <memory>
#include <vector>

#include "gfx/device.h"

namespace nfsu::validate {

// Ein Bild im Speicher: RGB, 3 Byte je Pixel, oben beginnend.
struct Image {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgb;

    // Anteil der Pixel in Prozent, die nicht exakt die Hintergrundfarbe haben.
    double coverage(uint32_t background_rgb) const;
};

class HiddenWindow {
public:
    HiddenWindow(int width, int height);
    ~HiddenWindow();
    HiddenWindow(const HiddenWindow&) = delete;
    HiddenWindow& operator=(const HiddenWindow&) = delete;
    HWND handle() const { return hwnd_; }

private:
    HWND hwnd_ = nullptr;
};

class Offscreen {
public:
    Offscreen(int width, int height);

    IDirect3DDevice9* d3d() const { return device_->get(); }
    int width() const { return width_; }
    int height() const { return height_; }

    // Löscht Farbe und Tiefe und beginnt die Szene. false, wenn das Gerät nicht bereit ist.
    bool begin(uint32_t clear_rgb);
    void end();
    // Liest den Bildpuffer (nach end()). Wirft bei Fehler.
    Image capture();

private:
    int width_, height_;
    HiddenWindow window_;
    std::unique_ptr<Device> device_;
};

}  // namespace nfsu::validate
