#pragma once
#include <d3d9.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "frontend/feng_renderer.h"
#include "frontend/font.h"
#include "frontend/front_end_flow.h"
#include "gfx/texture_cache.h"
#include "gfx/viewport.h"
#include "platform/joystick.h"

namespace nfsu {
class Window;
}

namespace nfsu::frontend {

// Das Hauptmenü als fertiges Modul: lädt Pakete, Texturen, Schriften und Sprachtexte aus dem
// Spielverzeichnis, nimmt Tasten an, spielt die Skripte ab und zeichnet. Nach außen nur RaceRequest.
//
//   FrontEnd menu(d3d, data_dir);
//   jedes Bild: menu.handle_input(window); menu.update(dt); menu.draw(w, h);
//               if (auto r = menu.take_race_request()) { ... Rennen r->track_id im Modus r->mode ... }
//
// Tasten: Pfeile wählen, Enter bestätigt, Rücktaste geht zurück (Escape schließt in Window das Fenster). Wartet die
// Tastenbelegung auf eine Eingabe, geht die nächste Taste bzw. der nächste Joystick-Eingang an sie. Auf USER PROFILE
// löscht D das markierte Profil und Q beendet (nach Rückfrage).
class FrontEnd {
public:
    FrontEnd(IDirect3DDevice9* device, const std::string& data_dir, const std::string& language = "English");

    // Flanken der Tasten aus dem Fensterzustand (Window::key_down meldet nur gedrückt/nicht gedrückt), bei der
    // Namenseingabe die getippten Zeichen.
    void handle_input(Window& window);
    void press(MenuKey key) { flow_.press(key); }
    void update(float dt_seconds) { flow_.update(dt_seconds * 1000.0f); }
    // Zeichnet in die laufende Szene (zwischen Device::begin_frame und end_frame).
    void draw(const ScreenRect& screen);

    std::optional<RaceRequest> take_race_request() { return flow_.take_race_request(); }
    const FrontEndFlow& flow() const { return flow_; }
    FrontEndFlow& flow() { return flow_; }

private:
    void capture(const Window& window);

    IDirect3DDevice9* device_;
    TextureCache textures_;
    std::vector<Font> fonts_;
    FrontEndFlow flow_;
    FengRenderer renderer_;
    static constexpr int kKeys = 10;
    bool keys_[kKeys] = {};
    bool held_[256] = {};  // Stand beim Warten auf eine Taste
    bool capturing_ = false;
    std::unique_ptr<Joystick> joystick_;  // nur während der Aufnahme im Reiter Joypad
    JoystickState joy_before_;
    bool joy_ready_ = false;
};

}  // namespace nfsu::frontend
