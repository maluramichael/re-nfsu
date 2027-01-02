#pragma once
// Spielmodi von nfsu.exe. Die Hauptschleife (main.cpp) kennt nur diese Schnittstelle: je Bild update, dann
// draw zwischen begin_frame und end_frame. Ein Modus wechselt in einen anderen über request(); main.cpp
// zerstört dann den alten Modus (Texturen, Stadt) und baut den neuen über make_mode.
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "assets/car_livery.h"
#include "frontend/scene_car.h"
#include "game/quick_race.h"
#include "gfx/color.h"
#include "options.h"
#include "physics/car_info.h"

namespace nfsu {
class CareerRun;
class Device;
class Window;
struct ActionState;
struct Settings;
namespace autopilot {
struct Scene;
}
}  // namespace nfsu

namespace nfsu::app {

class Display;
class GameAudio;
class NetPlay;
struct CareerStore;

// Was alle Modi teilen. Lebt so lange wie die Hauptschleife.
struct Context {
    const Options& options;
    Window& window;
    Device& device;
    GameAudio& audio;
    Display& display;                    // Fenstermodus, Lage der 640x480-Oberfläche (app/display.h)
    CareerStore* career;                 // Karriere mit Spielstand (app/career_store.h), nullptr ohne Eventdaten
    std::vector<std::string> menu_keys;  // -keys, die Menüs arbeiten sie nacheinander ab
    Settings& settings;                  // nfsu.ini samt OPTIONS-Menü (config/settings.h), die Menüs ändern sie
    const GameLanguage& language;        // of texts, speech and movies, fixed for the run (core/language.h)
    const ActionState* pad = nullptr;    // Gamepad des Autopiloten (-autopilot, -showcase), sonst nullptr
    CareerStore* home_career = nullptr;  // the player's own career; career points elsewhere after a teleporter jump
    // the copy a teleporter jump runs on, until the next menu. The {} keeps clang quiet about initializers that leave
    // it out.
    std::shared_ptr<CareerStore> sandbox{};  // NOLINT(readability-redundant-member-init)
    // race between games (app/net_play.h), from the first wait until the next menu
    std::shared_ptr<NetPlay> net{};  // NOLINT(readability-redundant-member-init)
    double now = 0;                  // s, the time Context::net gets
    // one-time notice after launch (renderer fallback), shown in the menu
    std::string startup_notice{};  // NOLINT(readability-redundant-member-init)
    // the car behind the menus, kept over a race for the next menu
    frontend::SceneCar menu_car{};  // NOLINT(readability-redundant-member-init)
};

// Split screen: what the second player drives.
struct SecondPlayer {
    std::string car;
    std::optional<UpgradeSpec> upgrades{};  // NOLINT(readability-redundant-member-init)  // from the car selection
    CarPartChoices car_parts{};             // NOLINT(readability-redundant-member-init)
};

struct ModeRequest {
    std::string mode;  // menu, race, track, car, movie, disclaimer; quit = Programmende (career_direct.h)
    std::string track;
    bool reverse = false;
    bool from_menu = false;   // Rennen kehrt nach dem Ziel (oder Rücktaste) ins Menü zurück
    std::string event{};      // Rennart wie -event; leer = aus den Optionen
    std::string car{};        // Spielerauto aus der Autowahl; leer = -car
    bool has_levels = false;  // Leistungsstufen aus dem Tuning (sonst -tune)
    std::array<int, 11> levels{};
    std::array<bool, 11> junkman{};  // unique performance parts (Career::junkman)
    int turbo_brand = 0;             // Career::turbo_brand, 0 = none chosen
    CarPartChoices car_parts{};      // Optikteile des Spielerautos (game/car_customization.h)
    // Quick race from the menu: what the options screen says instead of -laps and -difficulty.
    std::optional<QuickRaceOptions> options{};  // NOLINT(readability-redundant-member-init)
    // Several tracks in a row: the run with its stages and points, shared by the races of the series.
    std::shared_ptr<CareerRun> series{};   // NOLINT(readability-redundant-member-init)
    std::optional<SecondPlayer> second{};  // NOLINT(readability-redundant-member-init)  // two players on a split
                                           // screen (from the menu or -car2)
    // Karriere: Rennen der laufenden Etappe aus Context::career->run (game/career_run.h), nicht aus den Optionen.
    bool career = false;
    bool career_return = false;  // Menü: nach einem Karriererennen in den Underground-Knotenpunkt
    bool open_garage = false;    // menu: into the career garage, after its first movie
    bool online = false;         // menu: back in PLAY ONLINE after a race between games
    bool trailers = false;       // menu: back in OPTIONS, TRAILERS after one was played
    bool splash = false;         // menu: begin with the title page, after the title film
    // Nur "movie" (movie_mode.h, with_movies): Filmdateien der Reihe nach, danach then. "disclaimer" has a then too.
    std::vector<std::string> movies{};
    std::vector<std::string> movie_names{};  // NOLINT(readability-redundant-member-init): base names, subtitles
    uint32_t open_briefing = 0;              // menu: into the briefing of this event, after its movie
    std::string explainer{};                 // NOLINT(readability-redundant-member-init): menu, back after it
    std::shared_ptr<const ModeRequest> then{};
    // teleporter jump: career of this race and what follows it. The {} keeps clang quiet about initializers that leave
    // it out.
    std::shared_ptr<CareerStore> sandbox{};  // NOLINT(readability-redundant-member-init)
};

class Mode {
public:
    virtual ~Mode() = default;
    virtual const char* name() const = 0;
    virtual void update(float dt) = 0;
    virtual void draw() = 0;
    virtual Color clear_color() const { return color_xrgb(0, 0, 0); }
    // Maus im Fenster einfangen und ausblenden, solange das Fenster vorn ist (Rennen läuft). Menü, Pause und
    // Ansichten lassen sie frei.
    virtual bool captures_mouse() const { return false; }
    // The mode draws the pointer of the game itself (draw() asks Window::own_pointer), the one of the system is hidden.
    virtual bool draws_pointer() const { return false; }
    // Nur lesen: was gerade zu sehen ist, für den Autopiloten.
    virtual void observe(autopilot::Scene& /*scene*/) const {}
    // The window shall close. true: the mode has just opened a question and goes on; false: the program ends.
    virtual bool request_close() { return false; }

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
