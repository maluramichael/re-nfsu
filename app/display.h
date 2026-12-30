#pragma once
// Anzeige von nfsu.exe: Fenstermodus, Größe, Ganzzahl-Skalierung und Ränder. Alt+Enter schaltet zwischen Fenster
// und Vollbild (randlos oder exklusiv) um. Aufbau wie re-sacredgold (app/display.h dort, DisplayControl).
// Die Werte kommen aus nfsu.ini und der Kommandozeile (config/settings.h, options.h); beim Umschalten und Beenden
// schreibt Display nur seinen Teil der Datei zurück.
// Im Hintergrundmodus (-shot, -quit, -background, NFSU_BACKGROUND; core/background.h) wird nfsu.ini weder gelesen
// noch geschrieben: Fenster 1024x768, integer 0, nie Vollbild, Alt+Enter wirkungslos, Maus nie eingefangen. So
// bleiben Testbilder unabhängig von den Einstellungen des Spielers gleich.
#include <string>

#include "config/settings.h"

namespace nfsu {
class Device;
class Window;
}  // namespace nfsu

namespace nfsu::app {

class Display {
public:
    // automated: Hintergrundlauf (kein Vollbild, kein Speichern). ini_path: wohin Modus und Größe zurückgeschrieben
    // werden.
    Display(const DisplaySettings& settings, bool automated, const std::string& ini_path);

    const DisplaySettings& settings() const { return s_; }
    // Zeichenfläche für das erste Fenster.
    void initial_size(int& w, int& h) const;
    // Nach dem Anlegen von Fenster und Gerät: Startmodus einstellen.
    void open(Window& window, Device& device);
    // Alt+Enter: window <-> full screen.
    void toggle(Window& window, Device& device);
    // New values from the options (on leaving the graphics page): the main loop sets window mode and size with
    // apply_request between two frames. Nothing happens in background mode.
    void request(const DisplaySettings& wanted);
    // Integer scaling, borders and VSync take effect at once; window mode and size stay deferred.
    void request_live(const DisplaySettings& wanted);
    bool pending() const { return pending_; }
    void apply_request(Window& window, Device& device);
    // Schreibt die Einstellungen des OPTIONS-Menüs in nfsu.ini (nicht in automatischen Läufen).
    void save_options(const GameOptions& options);
    // Writes the graphics switches from the options screens to nfsu.ini (not in automated runs).
    void save_graphics(const GraphicsSettings& graphics);
    // Startup fallback: the selected renderer did not start, remember Automatic and write it to nfsu.ini.
    void set_renderer(render::Backend renderer);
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
    bool pending_ = false;
    bool pending_window_ = false;
    std::string ini_path_;
};

}  // namespace nfsu::app
