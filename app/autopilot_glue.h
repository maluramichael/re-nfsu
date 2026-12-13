#pragma once
// Verbindet den Autopiloten (engine/autopilot) mit dem Programm: liest den laufenden Modus (Mode::observe), drückt
// seine Tasten am Fenster wie eine Tastatur, hält sein Gamepad bereit (Context::pad), legt vor jedem Event eine Kopie
// des Spielstands ab und zeichnet beim Zuschauen die Einblendung.
#include <memory>
#include <string>

#include "autopilot/autopilot.h"
#include "gfx/video_surface.h"
#include "mode.h"
#include "physics/roll_watch.h"

namespace nfsu::app {

class AutopilotGlue {
public:
    explicit AutopilotGlue(const Options& options);

    const ActionState& pad() const { return pilot_.pad(); }
    // Vor Mode::update: ansehen, entscheiden, drücken.
    void frame(Context& ctx, const Mode& mode, float dt);
    void mode_changed() { pilot_.mode_changed(); }

    bool done() const { return pilot_.done(); }
    // Ergebnis ins Log (einmal); Exit-Code des Programms.
    int finish();
    // Einblendung "Rennen n/112, Hilfen: 1" oben links.
    // Zähler und aktueller Schritt oben rechts, mit dem Bild skaliert.
    void draw(IDirect3DDevice9* device, int screen_w, int screen_h);

private:
    void snapshot(const Context& ctx, uint32_t event) const;
    // Jede Stelle mit Rollwinkel über 45 Grad ins Log (#3994, tools/roll-spots.ps1).
    void watch_roll(const autopilot::Scene& scene, float dt);
    // Jede Aufnahme der Sprungkamera ins Log, zum Ansehen im Video (#3993).
    void watch_jump_camera(const autopilot::Scene& scene);

    autopilot::Autopilot pilot_;
    int held_ = 0;  // gedrückte Taste, wird im nächsten Bild losgelassen
    std::unique_ptr<VideoSurface> surface_;
    std::string step_;  // was der Autopilot gerade tut
    int text_width_ = 0;
    std::string shown_;
    bool reported_ = false;
    RollWatch roll_;
    double video_ = 0;        // Spielzeit seit Programmstart = Videozeit der Aufnahme (ein Bild je Schritt)
    double jump_since_ = -1;  // Videozeit, seit der die Sprungkamera läuft
    uint32_t event_ = 0;      // zuletzt begonnenes Event
};

}  // namespace nfsu::app
