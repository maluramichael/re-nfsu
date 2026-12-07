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
    // Alt+Enter: Fenster <-> Vollbild. Vorher müssen die D3DPOOL_DEFAULT-Ressourcen frei sein.
    void toggle(Window& window, Device& device);
    // Neue Werte aus den Optionen (beim Verlassen der Grafik): Ganzzahl und Ränder gelten gleich, Fenstermodus und
    // Größe stellt die Hauptschleife mit apply_request ein, nachdem die D3DPOOL_DEFAULT-Ressourcen frei sind.
    // Im Hintergrundmodus passiert nichts.
    void request(const DisplaySettings& wanted);
    bool pending() const { return pending_; }
    void apply_request(Window& window, Device& device);
    // Schreibt die Einstellungen des OPTIONS-Menüs in nfsu.ini (nicht in automatischen Läufen).
    void save_options(const GameOptions& options);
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
    std::string ini_path_;
};

}  // namespace nfsu::app
