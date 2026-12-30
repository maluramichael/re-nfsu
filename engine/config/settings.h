#pragma once
// Einstellungen von nfsu.ini. Spiel, Test und später der Launcher lesen und schreiben die Datei mit diesem Code
// (re-playbook HANDBUCH.md Abschnitt 10 und 11).
//
// Format: Zeilen "schlüssel = wert", # oder ; leitet einen Kommentar ein. Unbekannte Schlüssel bleiben beim
// Schreiben erhalten, ungültige Werte ändern nichts.
//   window     = windowed | borderless | exclusive   Modus beim Start
//   fullscreen = borderless | exclusive              wohin Alt+Enter aus dem Fenster schaltet
//   width, height                                    Zeichenfläche im Fenster (fehlt: größtes Vielfaches von 640x480)
//   integer    = 1 | 0                               Oberfläche ganzzahlig skalieren (gfx/viewport.h)
//   borders    = blur | black                        Ränder um das Menü
//   vsync      = 1 | 0                               auf die Bildausgabe warten (Vorgabe 1)
//   renderer   = auto | d3d9 | opengl                what draws (default auto: d3d9 on Windows, else opengl)
//   look       = original | enhanced                 the picture of the original or a richer one (default original)
//   reflections = screen | original                 wet road and mirror grow with the screen or keep their size
//                                                   (default screen)
//   gamma      = original | console                 colours as drawn or as the Xbox 360 shows them (default original)
//   performance_display = off | small | detailed     frames per second and latency, Ctrl+F11 in the game
//   performance_corner  = top_left | top_right | bottom_left | bottom_right   (default top_right)
//   skip_intro = 1 | 0                               Intro-Filme überspringen (Vorgabe 1)
//   traffic    = original | off                      Verkehr wie im Original (Vorgabe) oder keiner
//   street_props = original | return | off          signs and bins a car can knock over (config/street_props_mode.h)
//   start_scene = 1 | 0                              camera and rolling cars before the countdown (default 1)
//   multi_track = 1 | 0                              quick race with several tracks in a row (default 0)
//   cheats     = 1 | 0                               teleporter for testers in the F10 menu (default 0)
//   lobby      = <host[:port]> | none               server with the list of games for PLAY ONLINE
//   music_folder = <folder>                          own MP3s instead of the songs of the game (audio/own_music.h),
//                                                    empty: off. UTF-8, the whole line counts, also behind a #
//   language   = auto | English | French | ...        texts, speech and movies (core/language.h), default auto
//   gfx_*                                            graphics switches (config/graphics_options.h), default level 3
// Dazu die Schlüssel des OPTIONS-Menüs (Ton, Spiel, Belegung): config/game_options.h.
#include <string>

#include "config/game_options.h"
#include "config/graphics_options.h"
#include "config/street_props_mode.h"
#include "core/language.h"
#include "gfx/viewport.h"
#include "re/perf.h"
#include "render/backend.h"
#include "render/gamma.h"
#include "render/look.h"

namespace nfsu {

struct DisplaySettings {
    WindowMode mode = WindowMode::Windowed;
    WindowMode fullscreen = WindowMode::Borderless;
    int width = 0, height = 0;  // 0: Vorgabe nach Monitor
    bool integer_scale = true;
    bool blur_borders = true;
    bool vsync = true;
    render::Backend renderer = render::Backend::Auto;
    render::Look look = render::Look::Original;
    render::Reflections reflections = render::Reflections::Screen;
    render::Gamma gamma = render::Gamma::Original;
};

constexpr const char* kDefaultLobby = "games.devnetik.de:26191";
constexpr const char* kNoLobby = "none";

struct Settings {
    DisplaySettings display;
    bool skip_intro = true;
    bool traffic = true;  // traffic = original
    StreetPropsMode street_props = StreetPropsMode::Original;
    bool start_scene = true;   // the scene before the countdown
    bool multi_track = false;  // seventh mode of the quick race: a series of 3 to 8 races
    bool cheats = false;       // teleporter in the internal menu
    re::perf::Level performance_display = re::perf::kDefaultLevel;
    re::perf::Corner performance_corner = re::perf::kDefaultCorner;
    std::string lobby = kDefaultLobby;
    bool match_report = false;      // anonymous, after a network race (docs/module-net.md "Match report")
    std::string music_folder;       // UTF-8
    std::string language = "auto";  // of the copy, or one of core/language.h
    GraphicsSettings graphics;
    GameOptions options;
};

constexpr const char* kMusicFolderKey = "music_folder";

// "host", "host:port" or "none".
[[nodiscard]] bool is_lobby_setting(const std::string& value);

// Splits "key = value" and drops a comment. false for empty and comment lines.
bool split_setting_line(std::string line, std::string& key, std::string& value);
void parse_settings(const std::string& text, Settings& s);
// Text der ini. "previous" ist der alte Dateiinhalt: Zeilen mit unbekannten Schlüsseln werden übernommen.
std::string format_settings(const Settings& s, const std::string& previous = "");

// false, wenn die Datei fehlt (s bleibt dann unverändert).
bool load_settings(const std::string& path, Settings& s);
// false, wenn die Datei nicht schreibbar ist.
bool save_settings(const std::string& path, const Settings& s);

}  // namespace nfsu
