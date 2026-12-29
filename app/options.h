#pragma once
// Kommandozeile von nfsu.exe.
#include <optional>
#include <string>
#include <vector>

#include "config/settings.h"

namespace nfsu::app {

struct Options {
    std::string data_dir;  // Spielverzeichnis, Standard: Verzeichnis der Exe
    std::string mode;      // menu, race, track, car; leer = menu, Rückfall race
    std::string track = "1001";
    std::string car = "RX7";
    std::string car2;   // -car2: split screen, the second player's car; empty = one player
    std::string paint;  // Lackteil (Slot 30), leer = Serienlack aus car_visual
    std::string rim;    // Felge aus Cars/WHEELS, leer = Serienrad
    int laps = 2;
    int opponents = 3;              // KI-Gegner im Rennen, 0..3
    std::string event = "circuit";  // Rennart: circuit, sprint, knockout, freerun, drag, drift
    int difficulty = 1;             // 0 leicht, 1 mittel, 2 schwer ([0x78a3fc])
    int tune = 0;                   // level 0..3 of all paths of the player (UpgradeSpec::all)
    // -traffic 0..3: Verkehrsstufe fest (None, Light, Medium, Heavy), -1 = wie im Original je Rennen (und nfsu.ini)
    int traffic = -1;
    // -street-props original|return|off, goes before nfsu.ini (street_props)
    std::optional<StreetPropsMode> street_props;
    // -start-scene on|off, goes before nfsu.ini (start_scene). On also plays it in hidden runs and with -autodrive.
    std::optional<bool> start_scene;
    bool reverse = false;
    bool autodrive = false;  // Spielerauto fährt die KI (Läufe ohne Tastatur, Prüfung von Runden und Ziel)
    bool mute = false;
    float time_scale = 1;     // -speed <faktor>: Zeitraffer für Prüfläufe
    bool turbo = false;       // -turbo: so schnell wie die CPU kann, gezeichnet wird nur für -shot (immer Hintergrund)
    bool debug = false;       // -debug: Prüfhilfen (Rückfall aufs Rennen, wenn das Menü nicht lädt)
    bool background = false;  // -background (oder -shot/-quit): Hintergrundmodus, core/background.h
    bool walls = false;       // Kollisionswände als Linien zeichnen (track, race)
    std::vector<float> cam;   // track: Kamera x, y, z, Kurs, Neigung (Grad)
    double quit_after = 0;    // Sekunden, 0 = nie
    std::string shot_path;    // Bild speichern und beenden
    double shot_at = 5;
    double fixed_dt = 0;            // > 0: feste Schrittweite, Zeit = Bilder * Schritt (Läufe mit gleichem Ergebnis)
    std::vector<std::string> keys;  // Menütasten nacheinander: up, down, left, right, accept, back
    // Anzeige (app/display.h), leer bzw. 0/-1 = aus nfsu.ini
    std::string window;                 // windowed, borderless, exclusive
    int res_width = 0, res_height = 0;  // -res BxH: Zeichenfläche im Fenster
    int integer_scale = -1;             // -integer 0|1
    std::string borders;                // -borders blur|black
    std::string renderer;               // -renderer auto|d3d9|opengl
    std::string look;                   // -look original|enhanced
    std::string reflections;            // -reflections screen|original
    std::string gamma;                  // -gamma original|console
    std::string music_folder;           // -music-folder <folder>, UTF-8, empty = from nfsu.ini
    std::string language;               // -language auto|English|German|..., empty = from nfsu.ini
    int skip_intro = -1;                // -skipintro (1) / -intro (0): Intro-Filme; -1 = aus nfsu.ini, sonst Vorgabe an
    std::string movie;                  // -movie <name>: einen Film aus Movies/ spielen, dann Menü (app/movie_mode.h)
    std::string career_file;            // -career <datei>: Spielstand der Karriere (app/career_store.h)
    std::string profile_dir;            // -profiles <ordner>: Spielerprofile aus diesem Ordner, auch in Testläufen
    int event_id = -1;                  // -event-id <n>: Karriererennen n ohne Menü, dann Ende (app/career_direct.h)
    // Über-Auto (-overcar <leistung>[,<griff>]), nur Spielerauto; Vorgabe mit -autopilot: kAutopilotCar
    float over_power = 1, over_grip = 1;
    bool over_car_given = false;  // -overcar on the command line, else -autopilot picks autopilot_car(mode)
    bool autopilot = false;       // -autopilot: der Autopilot spielt das Spiel (engine/autopilot), immer im Hintergrund
    // -autopilot-from <n>: mit dem Spielstand vor Event n beginnen (Schnappschuss eines früheren Laufs in
    // <profiles>/snapshots), -autopilot-to <n>: nach Event n aufhören; 0 = Anfang bzw. Abspann
    int autopilot_from = 0, autopilot_to = 0;
    // -showcase: derselbe Lauf sichtbar zum Zuschauen (re-playbook Abschnitt 31)
    bool showcase = false;
    std::vector<int> showcase_window;  // -showcase-window x,y,b,h: Außenmaß in Pixeln
    float showcase_speed = 1;          // -showcase-speed <n>
    bool showcase_sound = false;       // -showcase-sound, sonst stumm
    bool showcase_hold = false;        // -showcase-hold: Fenster nach dem Ende offen lassen
    bool showcase_nomusic = false;     // -showcase-nomusic: ohne Musik, Filme stumm; sonst alle Töne
    // -showcase-record <datei.mp4>: derselbe Lauf unsichtbar in 1x als Video 1920x1080 mit Ton (app/recorder.h)
    std::string record_path;
    // Race between games (app/net_play.h): -net-host <players> waits for the others and starts the race of -track,
    // -event and -laps, -net-join <ip[:port]> takes part in it.
    int net_host = 0;
    std::string net_join;
    int net_port = 0;                               // -net-port, 0: 3658 as host, else any free one
    std::string net_name;                           // -net-name, empty = name of the profile
    std::string lobby;                              // -lobby <host[:port]>|none, empty = from nfsu.ini
    std::optional<bool> match_report;               // -match-report on|off, empty = from nfsu.ini
    double net_delay_ms = 0, net_loss_percent = 0;  // -net-line <ms>,<percent>: a bad line on purpose, for tests
};

Options parse_options(int argc, char** argv);

// Gültige Einstellungen für diesen Lauf: Kommandozeile vor nfsu.ini vor Vorgabe. Hintergrundläufe lesen die ini
// nicht (feste Anzeige, damit Testbilder gleich bleiben).
Settings effective_settings(const Options& opt, const std::string& ini_path);

// Kurzhilfe für Fehlermeldungen.
const char* usage();

}  // namespace nfsu::app
