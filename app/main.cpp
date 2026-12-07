// nfsu.exe: eigenständige Engine für Need for Speed Underground.
// Liegt im Spielverzeichnis (statt Speed.exe) oder bekommt es per -data <pfad>. Optionen: app/options.cpp.
//   menu:  Hauptmenü (Pfeile, Enter, Rücktaste), Quick Race startet ein Rennen und kehrt nach dem Ziel zurück
//   race:  Rennen gegen KI (Pfeile fahren, Umschalt Handbremse, C Kamera, R zurücksetzen; Belegung 0x702c98)
//   track: Stadt einer Strecke, freie Kamera (W/A/S/D, Q/E, Pfeile, Umschalt)
//   car:   ein Auto zum Ansehen, Kamera kreist (Pfeile)
//   movie: Filme (Vorspann, Story; -movie <name>), Esc/Enter/Klick überspringt
// Ohne -mode startet das Menü; scheitert es (fehlende FrontEnd-Daten), gibt es eine Fehlermeldung (mit -debug das
// Rennen).
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>

#include "career_direct.h"
#include "career_store.h"
#include "core/background.h"
#include "core/file.h"
#include "core/frame_clock.h"
#include "core/log.h"
#include "display.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "media/movie_names.h"
#include "menu_mode.h"
#include "mode.h"
#include "movie_mode.h"
#include "options.h"
#include "platform/window.h"
#include "race_mode.h"
#include "viewer_modes.h"

namespace nfsu::app {

std::unique_ptr<Mode> make_mode(Context& ctx, const ModeRequest& r) {
    const std::string track = r.track.empty() ? ctx.options.track : r.track;
    log_line("Modus %s%s%s", r.mode.c_str(), r.mode == "race" || r.mode == "track" ? ", Strecke " : "",
             r.mode == "race" || r.mode == "track" ? track.c_str() : "");
    if (r.mode == "menu") return std::make_unique<MenuMode>(ctx, r);
    if (r.mode == "race") {
        ModeRequest race = r;
        race.track = track;
        if (race.event.empty()) race.event = ctx.options.event;
        if (race.car.empty()) race.car = ctx.options.car;
        return std::make_unique<RaceSession>(ctx, race);
    }
    if (r.mode == "track") return std::make_unique<TrackViewer>(ctx, track);
    if (r.mode == "car") return std::make_unique<CarViewer>(ctx);
    if (r.mode == "movie") return std::make_unique<MovieMode>(ctx, r);
    throw std::runtime_error("Unbekannter Modus " + r.mode);
}

namespace {

class Clock {
public:
    Clock() {
        QueryPerformanceFrequency(&freq_);
        QueryPerformanceCounter(&start_);
    }
    double seconds() const {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        return double(now.QuadPart - start_.QuadPart) / double(freq_.QuadPart);
    }

private:
    LARGE_INTEGER freq_, start_;
};

std::unique_ptr<Mode> first_mode(Context& ctx, bool skip_intro) {
    const Options& opt = ctx.options;
    // -event-id, -autocareer: ohne Menü und Filme ins Karriererennen. nullptr: nichts zu fahren.
    if (career_direct(opt)) {
        const ModeRequest r = start_career_direct(ctx);
        return r.mode == "quit" ? nullptr : make_mode(ctx, r);
    }
    // -movie spielt einen Film, sonst läuft vor dem Menü der Vorspann, wenn skip_intro aus ist. Danach Menü.
    const bool intro = !skip_intro && (opt.mode.empty() || opt.mode == "menu");
    if (!opt.movie.empty() || intro) {
        const std::vector<std::string> names =
            opt.movie.empty() ? media::intro_movie_names() : std::vector<std::string>{opt.movie};
        const ModeRequest r = with_movies(opt.data_dir, names, {"menu", "", false, false});
        if (r.mode == "movie") return make_mode(ctx, r);
    }
    if (!opt.mode.empty()) return make_mode(ctx, {opt.mode, opt.track, opt.reverse, false});
    try {
        return make_mode(ctx, {"menu", "", false, false});
    } catch (const std::exception& e) {
        // Normaler Start: das Spiel beginnt im Menü, ohne Menü gibt es eine Fehlermeldung. Der Rückfall aufs Rennen
        // ist eine Prüfhilfe und gilt nur mit -debug (der Autor, 05.12.2026: Debug nur, wenn man es so startet).
        if (!opt.debug) throw;
        log_line("Menü geht nicht (%s), -debug: starte das Rennen", e.what());
        return make_mode(ctx, {"race", opt.track, opt.reverse, false});
    }
}

// Wechsel in einen anderen Modus. Der alte wird vorher zerstört (Stadt, Texturen), damit nicht beide im
// Speicher liegen. Scheitert ein Rennen aus dem Menü (Daten fehlen), geht es zurück ins Menü.
std::unique_ptr<Mode> switch_mode(Context& ctx, std::unique_ptr<Mode> current, const ModeRequest& r) {
    const std::string from = current->name();
    current.reset();
    try {
        return make_mode(ctx, r);
    } catch (const std::exception& e) {
        log_line("Wechsel %s -> %s gescheitert: %s", from.c_str(), r.mode.c_str(), e.what());
        if (r.mode == "menu" || career_direct(ctx.options)) throw;
        return make_mode(ctx, {"menu", "", false, false});
    }
}

int run() {
    log_open(path_join(exe_directory(), "nfsu.log"));  // vor den Optionen, damit auch ihre Fehler im Log stehen
    const Options opt = parse_options(__argc, __argv);
    log_line("nfsu: Spielverzeichnis %s, Modus %s", opt.data_dir.c_str(),
             opt.mode.empty() ? "(Standard)" : opt.mode.c_str());

    const std::string ini = path_join(exe_directory(), "nfsu.ini");
    Settings settings = effective_settings(opt, ini);
    log_line("Intro-Filme: %s", settings.skip_intro ? "übersprungen (skip_intro)" : "an");
    Display display(settings.display, opt.background, ini);
    int win_w = 0, win_h = 0;
    display.initial_size(win_w, win_h);
    settings.display.width = win_w;  // OPTIONS zeigt die Größe, die gilt, auch ohne Eintrag in der ini
    settings.display.height = win_h;
    Window window("Need for Speed Underground (nfsu)", win_w, win_h);
    Device device(window.handle(), window.width(), window.height());
    display.open(window, device);
    GameAudio audio(window.handle(), opt.data_dir,
                    opt.mute || opt.background);  // Hintergrund: kein Ton  // nach dem Fenster: wird vor ihm zerstört
    audio.set_volumes(settings.options);
    std::unique_ptr<CareerStore> career = CareerStore::open(opt);
    Context ctx{opt, window, device, audio, display, career.get(), opt.keys, settings};
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks): der unique_ptr besitzt den Modus
    std::unique_ptr<Mode> mode = first_mode(ctx, settings.skip_intro);

    // -fixed-dt: Simulationszeit statt Uhrzeit, damit Läufe mit -shot Bild für Bild gleich sind.
    Clock wall_clock;
    double simulated = 0;
    auto time_now = [&]() { return opt.fixed_dt > 0 ? simulated : wall_clock.seconds(); };
    FrameClock frame_clock(time_now(), opt.time_scale);  // die eine Zeitquelle (core/frame_clock.h)
    while (mode && window.pump_messages()) {
        if (opt.fixed_dt > 0) simulated += opt.fixed_dt;
        const double now = time_now();
        // -speed: Zeitraffer für Prüfläufe (mit -testpilot ist ein Rennen dann in Sekunden gefahren).
        const float dt = frame_clock.step(now);
        if (opt.quit_after > 0 && now > opt.quit_after) break;
        if (window.take_fullscreen_toggle()) {  // Alt+Enter
            mode->release_device_resources();
            display.toggle(window, device);
            settings.display = display.settings();  // OPTIONS zeigt Modus und Größe, die gelten
        }
        if (display.pending()) {  // OPTIONS: Fenstermodus oder Größe geändert
            mode->release_device_resources();
            display.apply_request(window, device);
            settings.display = display.settings();
        }
        if (window.take_resized()) {
            mode->release_device_resources();  // D3DPOOL_DEFAULT-Ziele (Cubemap, Spiegelung, Unschärfe) vor dem Reset
            device.resize(window.width(), window.height());
        }

        mode->update(dt);
        audio.update();  // EA Trax: nächstes Lied, wenn eines zu Ende ist
        window.set_mouse_capture(display.may_capture_mouse() && mode->captures_mouse());
        if (auto r = mode->take_request()) {
            if (r->mode == "quit") break;
            mode = switch_mode(ctx, std::move(mode), *r);
            frame_clock.jump(time_now());  // die eine Stelle für Sprünge
            continue;
        }

        // -turbo: nicht zeichnen (kein Present, kein Warten auf VSync); nur die letzten Bilder vor -shot, damit
        // Zustände, die erst beim Zeichnen entstehen (Unschärfe, Spiegelung), gefüllt sind.
        if (opt.turbo && (opt.shot_path.empty() || now < opt.shot_at - 4 * opt.fixed_dt)) continue;

        // Verlorenes Gerät (Alt-Tab, Vollbild): begin_frame setzt es zurück, vorher müssen die Ziele weg.
        if (device.get()->TestCooperativeLevel() == D3DERR_DEVICENOTRESET) mode->release_device_resources();
        if (!device.begin_frame(mode->clear_color())) {
            Sleep(50);
            continue;
        }
        // Jedes Bild: das Menü verstellt Zustände (Culling, Mischen, Z), die Welt erwartet die feste Pipeline.
        setup_fixed_function(device.get());
        mode->draw();
        device.end_frame();
        if (!opt.shot_path.empty() && now >= opt.shot_at) {
            log_line("Bild %s (Modus %s): %s", opt.shot_path.c_str(), mode->name(),
                     device.save_screenshot(opt.shot_path) ? "gespeichert" : "FEHLER");
            break;
        }
    }
    if (opt.turbo) log_line("Turbo: %.1f s Spielzeit in %.1f s", simulated * opt.time_scale, wall_clock.seconds());
    display.save(window);
    log_line("nfsu: beendet");
    return 0;
}

}  // namespace
}  // namespace nfsu::app

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    try {
        return nfsu::app::run();
    } catch (const std::exception& e) {
        nfsu::log_line("Fehler: %s", e.what());
        // Automatische Läufe (-shot, -quit) dürfen nie mit einem modalen Fenster hängen bleiben:
        // nur Log (nfsu.log neben der Exe) und Exit-Code 1.
        bool automated = nfsu::background_mode();
        for (int i = 1; i < __argc; ++i) {
            const std::string a = __argv[i];
            if (a.find("shot") != std::string::npos || a.find("quit") != std::string::npos) automated = true;
        }
        if (!automated) MessageBoxA(nullptr, e.what(), "nfsu", MB_ICONERROR | MB_OK);
        return 1;
    }
}
