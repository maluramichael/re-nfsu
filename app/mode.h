#pragma once
// Spielmodi von nfsu.exe. Die Hauptschleife (main.cpp) kennt nur diese Schnittstelle: je Bild update, dann
// draw zwischen begin_frame und end_frame. Ein Modus wechselt in einen anderen über request(); main.cpp
// zerstört dann den alten Modus (Texturen, Stadt) und baut den neuen über make_mode.
#include <d3d9.h>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "options.h"

namespace nfsu {
class Device;
class Window;
}  // namespace nfsu

namespace nfsu::app {

class Display;
class GameAudio;
struct CareerStore;

// Was alle Modi teilen. Lebt so lange wie die Hauptschleife.
struct Context {
    const Options& options;
    Window& window;
    Device& device;
    GameAudio& audio;
    Display& display;  // Fenstermodus, Lage der 640x480-Oberfläche (app/display.h)
    CareerStore* career;  // Karriere mit Spielstand (app/career_store.h), nullptr ohne Eventdaten
    std::vector<std::string> menu_keys;  // -keys, das erste Menü arbeitet sie ab
};

struct ModeRequest {
    std::string mode;  // menu, race, track, car
    std::string track;
    bool reverse = false;
    bool from_menu = false;  // Rennen kehrt nach dem Ziel (oder Rücktaste) ins Menü zurück
    std::string event;       // Rennart wie -event; leer = aus den Optionen
    std::string car;         // Spielerauto aus der Autowahl; leer = -car
    bool has_levels = false; // Leistungsstufen aus dem Tuning (sonst -tune)
    std::array<int, 11> levels{};
    // Karriere (game/career.h): Werte aus dem Event statt aus den Optionen. career_event < 0: kein Karriererennen.
    int career_event = -1;
    int difficulty = -1;     // 0..2, < 0 = -difficulty
    int laps = 0;            // 0 = -laps
    int opponents = -1;      // < 0 = -opponents
    float time_limit = 0;    // Time-Trial-Ersatz: Sieg nur unter dieser Zeit (s), 0 = keine
    bool career_return = false;  // Menü: nach einem Karriererennen in den Underground-Knotenpunkt
};

class Mode {
public:
    virtual ~Mode() = default;
    virtual const char* name() const = 0;
    virtual void update(float dt) = 0;
    virtual void draw() = 0;
    virtual D3DCOLOR clear_color() const { return D3DCOLOR_XRGB(0, 0, 0); }
    // Vor IDirect3DDevice9::Reset (Fenstergröße, verlorenes Gerät): alle D3DPOOL_DEFAULT-Ressourcen freigeben.
    // Der Modus legt sie beim nächsten draw selbst neu an.
    virtual void release_device_resources() {}
    // Maus im Fenster einfangen und ausblenden, solange das Fenster vorn ist (Rennen läuft). Menü, Pause und
    // Ansichten lassen sie frei.
    virtual bool captures_mouse() const { return false; }

    std::optional<ModeRequest> take_request() {
        std::optional<ModeRequest> r = std::move(request_);
        request_.reset();
        return r;
    }

protected:
    void request(ModeRequest r) { request_ = std::move(r); }

private:
    std::optional<ModeRequest> request_;
};

// Baut den gewünschten Modus. Wirft, wenn Daten fehlen.
std::unique_ptr<Mode> make_mode(Context& ctx, const ModeRequest& r);

}  // namespace nfsu::app
