#pragma once
#include <optional>
#include <string>
#include <vector>

#include "frontend/context_help.h"
#include "frontend/feng_renderer.h"
#include "frontend/font.h"
#include "frontend/front_end_flow.h"
#include "frontend/menu_input.h"
#include "gfx/gfx_device.h"
#include "gfx/texture_cache.h"
#include "gfx/viewport.h"
#include "platform/window.h"

namespace nfsu::frontend {

// Das Hauptmenü als fertiges Modul: lädt Pakete, Texturen, Schriften und Sprachtexte aus dem
// Spielverzeichnis, nimmt Tasten an, spielt die Skripte ab und zeichnet. Nach außen nur RaceRequest.
//
//   FrontEnd menu(d3d, data_dir);
//   jedes Bild: menu.handle_input(window); menu.update(dt); menu.draw(w, h);
//               if (auto r = menu.take_race_request()) { ... Rennen r->track_id im Modus r->mode ... }
//
// Tasten: Pfeile wählen, Enter bestätigt, Rücktaste und Escape gehen zurück (im Hauptmenü mit Rückfrage zum Abmelden,
// ohne Profil zum Beenden; der Aufrufer schaltet dafür Window::set_escape_closes aus). Wartet die Tastenbelegung auf
// eine Eingabe, geht die nächste Taste bzw. der nächste Joystick-Eingang an sie. Auf USER PROFILE löscht D das
// markierte Profil und Q beendet (nach Rückfrage).
class FrontEnd {
public:
    FrontEnd(GfxDevice* device, const std::string& data_dir, const std::string& language = "English");

    // Flanken der Tasten aus dem Fensterzustand (Window::key_down meldet nur gedrückt/nicht gedrückt), bei der
    // Namenseingabe die getippten Zeichen.
    // Mouse: the pointer of the window on screen, the rectangle draw() got last.
    void handle_input(Window& window);
    void press(MenuKey key) { flow_.press(key); }
    void update(double dt_seconds);
    // Zeichnet in die laufende Szene (zwischen Device::begin_frame und end_frame).
    void draw(const ScreenRect& screen);
    // Pointer of the menu, above everything else.
    void draw_pointer(const MenuPointer& pointer, const ScreenRect& screen);
    // Titelseite: ihr Hintergrund liegt hinter dem 3D-Auto, also vor der Szene zeichnen.
    void draw_behind(const ScreenRect& screen);

    std::optional<RaceRequest> take_race_request() { return flow_.take_race_request(); }
    // The songs of the EA TRAX screen (FrontEndFlow::set_songs) and the one that has just started.
    void set_songs(const std::vector<SongName>& songs);
    void show_song(const SongName& song) { flow_.show_song(song_text(song, fonts_, kChyronFields)); }
    const MenuPointer& pointer() const { return pointer_; }
    const FrontEndFlow& flow() const { return flow_; }
    FrontEndFlow& flow() { return flow_; }

private:
    [[maybe_unused]] GfxDevice* device_;
    TextureCache textures_;
    std::vector<Font> fonts_;
    FrontEndFlow flow_;
    ContextHelp help_;
    FengRenderer renderer_;
    MenuInput input_;
    ScreenRect screen_;  // of the last draw
    MenuPointer pointer_;
};

}  // namespace nfsu::frontend
