#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "gfx/gfx_device.h"
#include "platform/os.h"
#include "render/device.h"

namespace nfsu {

using render::DisplayMode;
using render::NoDeviceError;
// Exitcode von nfsu_validate bei NoDeviceError. Nicht 3: damit endet auch abort().
constexpr int kExitNoDevice = 77;

// Was Device tut, wenn es kein Gerät der Grafikkarte gibt: Fail wirft NoDeviceError (Standard, Tests und Spieler),
// NullDevice nimmt ein Gerät ohne Rastern (unbeaufsichtigte Autopilot-Läufe bei gesperrtem Bildschirm).
enum class WithoutGpu { Fail, NullDevice };

struct DeviceOptions {
    WithoutGpu without_gpu = WithoutGpu::Fail;
    render::Backend backend = render::Backend::Auto;
    render::Look look = render::Look::Original;
    render::Reflections reflections = render::Reflections::Screen;
    bool vsync = true;
};

// The graphics device of the game's window. Which backend draws is decided in engine/render/device.cpp.
class Device {
public:
    Device(HWND window, int width, int height, const DeviceOptions& options = {});
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    Device(Device&&) = delete;
    Device& operator=(Device&&) = delete;

    GfxDevice* get() const { return device_.get(); }
    const render::DeviceStartup& startup() const { return startup_; }

    // false, wenn das Gerät gerade verloren ist und dieses Bild ausfallen muss.
    bool begin_frame(uint32_t clear_argb) { return device_->begin_frame(clear_argb); }
    // present false: nur die Szene schließen (Aufnahme: kein Warten auf VSync, Bildpuffer bleibt gültig).
    void end_frame(bool present = true) { device_->end_frame(present); }
    // Wait for the screen between frames (VSync).
    void set_vsync(bool enabled) { device_->set_vsync(enabled); }
    bool lost() const { return device_->lost(); }
    // Fenster und randlos: Bildpuffer folgt der Zeichenfläche. Im exklusiven Vollbild ohne Wirkung.
    void resize(int width, int height) { device_->resize(width, height); }

    // Fenstermodus des Geräts (app/display.cpp). set_windowed: Fenster oder randlos, Bildpuffer width x height.
    // set_exclusive: echter Vollbildmodus, der nächste vorhandene (find_mode). false: abgelehnt, das Gerät ist dann
    // wieder im Fenster.
    bool set_windowed(int width, int height) { return device_->set_windowed(width, height); }
    bool set_exclusive(const DisplayMode& mode) { return device_->set_exclusive(mode); }
    bool find_mode(int width, int height, DisplayMode& out) const { return device_->find_mode(width, height, out); }
    bool exclusive() const { return device_->exclusive(); }

    // Schreibt den aktuellen Bildpuffer als 24-Bit-BMP (nach end_frame aufrufen). false bei Fehler.
    bool save_screenshot(const std::string& path) { return device_->save_screenshot(path); }
    // Der Bildpuffer als BGRA, Zeilen von oben nach unten. false bei Fehler.
    bool read_back_buffer(std::vector<uint8_t>& bgra) { return device_->read_back_buffer(bgra); }

    int width() const { return device_->width(); }
    int height() const { return device_->height(); }

private:
    render::DeviceStartup startup_;
    std::unique_ptr<GfxDevice> device_;
};

}  // namespace nfsu
