#pragma once
// Anzeige: Fenstermodi und die Lage der 640x480-Oberfläche (Menü, HUD, Streckenkarte) im Bildpuffer.
// Reine Rechnung ohne Fenster und Gerät, getestet in tests/test_viewport.cpp. Gleiche Regeln wie re-sacredgold
// (engine/gfx/viewport.cpp dort, make_ui_scale), dort mit 1024x768 statt 640x480.
#include <string>

namespace nfsu {

enum class WindowMode { Windowed, Borderless, Exclusive };

const char* window_mode_name(WindowMode m);  // windowed, borderless, exclusive
bool parse_window_mode(const std::string& s, WindowMode& out);

// Rechteck im Bildpuffer in Pixeln. Darf über den Rand ragen (aufgerundeter Ganzzahlfaktor).
struct ScreenRect {
    float x = 0, y = 0, w = 0, h = 0;
};

inline ScreenRect full_screen(int width, int height) {
    return {0, 0, float(width), float(height)};
}

// Virtueller Schirm des Originals: FEng und HUD rechnen in 640 x 480 (frontend/feng_renderer.cpp).
constexpr int kVirtualWidth = 640, kVirtualHeight = 480;

// Lage des virtuellen Schirms: ein Faktor für beide Achsen (4:3 bleibt), mittig. integer_scale: auf den nächsten
// ganzen Faktor runden, solange das Bild höchstens rund 10 % über den Bildpuffer ragt (dann fallen nur Ränder des
// Hintergrunds weg), sonst abrunden; verkleinerte das Abrunden um mehr als ein Viertel, bleibt der Faktor gebrochen.
// Unter Faktor 1 bleibt der Faktor, wie er ist.
ScreenRect ui_rect(int screen_w, int screen_h, bool integer_scale, int virt_w = kVirtualWidth,
                   int virt_h = kVirtualHeight);

// Vorgabegröße des Fensters (ohne nfsu.ini): größtes ganzes Vielfaches von 640x480, das in die Arbeitsfläche
// passt (Rahmen abgezogen), mindestens 640x480. So ist die Oberfläche im Fenster ohne Ränder scharf.
void default_window_size(int work_w, int work_h, int frame_w, int frame_h, int& w, int& h);

}  // namespace nfsu
