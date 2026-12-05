#pragma once
// Anzeige von nfsu.exe: Fenstermodus, Größe, Ganzzahl-Skalierung und Ränder, gespeichert in nfsu.ini neben der
// Exe. Alt+Enter schaltet zwischen Fenster und Vollbild (randlos oder exklusiv) um. Aufbau wie re-sacredgold
// (app/display.h dort, DisplayControl).
//
// nfsu.ini (Zeilen "schlüssel = wert", # oder ; leitet Kommentare ein, Unbekanntes wird übergangen):
//   window     = windowed | borderless | exclusive   Modus beim Start
//   fullscreen = borderless | exclusive              wohin Alt+Enter aus dem Fenster schaltet
//   width, height                                    Zeichenfläche im Fenster (fehlt: größtes Vielfaches von 640x480)
//   integer    = 1 | 0                               Oberfläche ganzzahlig skalieren (10-%-Regel, gfx/viewport.h)
//   borders    = blur | black                        Ränder um das Menü
// Kommandozeile geht vor: -window, -res BxH, -integer 0|1, -borders blur|black.
// Im Hintergrundmodus (-shot, -quit, -background, NFSU_BACKGROUND; core/background.h) wird nfsu.ini weder gelesen
// noch geschrieben: Fenster 1024x768, integer 0, nie Vollbild, Alt+Enter wirkungslos, Maus nie eingefangen. So
// bleiben Testbilder unabhängig von den Einstellungen des Spielers gleich.
#include <string>

#include "gfx/viewport.h"

namespace nfsu {
class Device;
class Window;
}  // namespace nfsu

namespace nfsu::app {

struct Options;

struct DisplaySettings {
    WindowMode mode = WindowMode::Windowed;
    WindowMode fullscreen = WindowMode::Borderless;
    int width = 0, height = 0;  // 0: Vorgabe nach Monitor
    bool integer_scale = true;
    bool blur_borders = true;
};

// Liest "schlüssel = wert"-Zeilen in s (für nfsu.ini und den Test).
void parse_display_ini(const std::string& text, DisplaySettings& s);
std::string format_display_ini(const DisplaySettings& s);

class Display {
public:
    explicit Display(const Options& opt);

    const DisplaySettings& settings() const { return s_; }
    // Zeichenfläche für das erste Fenster.
    void initial_size(int& w, int& h) const;
    // Nach dem Anlegen von Fenster und Gerät: Startmodus einstellen.
    void open(Window& window, Device& device);
    // Alt+Enter: Fenster <-> Vollbild. Vorher müssen die D3DPOOL_DEFAULT-Ressourcen frei sein.
    void toggle(Window& window, Device& device);
    // Lage der 640x480-Oberfläche im Bildpuffer.
    ScreenRect ui_rect(const Device& device) const;
    // Maus einfangen erlaubt (nicht in automatischen Läufen, die sollen den Zeiger des Entwicklers nicht sperren).
    bool may_capture_mouse() const { return !automated_; }
    // Speichert Modus und Fenstergröße in nfsu.ini (nicht in automatischen Läufen).
    void save(const Window& window);

private:
    void apply(Window& window, Device& device, WindowMode mode);

    DisplaySettings s_;
    WindowMode current_ = WindowMode::Windowed;
    bool automated_ = false;
    std::string ini_path_;
};

}  // namespace nfsu::app
