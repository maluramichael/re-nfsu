// nfsu.exe: eigenständige Engine für Need for Speed Underground.
// Liegt im Spielverzeichnis (statt Speed.exe) oder bekommt es per -data <pfad>. Optionen: app/options.cpp.
//   menu:  Hauptmenü (Pfeile, Enter, Rücktaste), Quick Race startet ein Rennen und kehrt nach dem Ziel zurück
//   race:  Rennen gegen KI (Pfeile fahren, Umschalt Handbremse, C Kamera, R zurücksetzen; Belegung 0x702c98)
//   track: Stadt einer Strecke, freie Kamera (W/A/S/D, Q/E, Pfeile, Umschalt)
//   car:   ein Auto zum Ansehen, Kamera kreist (Pfeile)
//   movie: Filme (Vorspann, Story; -movie <name>), Esc/Enter/Klick überspringt
// Ohne -mode startet das Menü; scheitert es (fehlende FrontEnd-Daten), gibt es eine Fehlermeldung (mit -debug das
// Rennen).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "autopilot_glue.h"
#include "autopilot_snapshot.h"
#include "career_direct.h"
#include "career_store.h"
#include "config/game_folder.h"
#include "core/background.h"
#include "core/file.h"
#include "core/frame_clock.h"
#include "core/log.h"
#include "disclaimer_mode.h"
#include "display.h"
#include "frontend/language.h"
#include "fx/console_gamma.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "internal_menu.h"
#include "loading_page.h"
#include "menu_mode.h"
#include "mode.h"
#include "movie_mode.h"
#include "net_play.h"
#include "nfsu_version.h"
#include "options.h"
#include "perf_overlay.h"
#include "platform/error_box.h"
#include "platform/os.h"
#include "platform/window.h"
#include "race_mode.h"
#include "re/mem_limit.h"
#include "recorder.h"
#include "start_log.h"
#include "viewer_modes.h"

namespace nfsu::app {

namespace {

// NFSU_TEST_LOAD_SECONDS (only for tests, no switch): a race takes that much longer to load, like on a slow disk.
void wait_like_slow_disk() {
    if (const char* const seconds = std::getenv("NFSU_TEST_LOAD_SECONDS"))
        std::this_thread::sleep_for(std::chrono::seconds(std::atoi(seconds)));
}

std::unique_ptr<Mode> load_race(Context& ctx, const ModeRequest& race) {
    const auto keep_alive = ctx.net ? ctx.net->keep_alive_while_loading() : nullptr;
    wait_like_slow_disk();
    return std::make_unique<RaceSession>(ctx, race);
}

}  // namespace

std::unique_ptr<Mode> make_mode(Context& ctx, const ModeRequest& r) {
    const std::string track = r.track.empty() ? ctx.options.track : r.track;
    log_line("Modus %s%s%s", r.mode.c_str(), r.mode == "race" || r.mode == "track" ? ", Strecke " : "",
             r.mode == "race" || r.mode == "track" ? track.c_str() : "");
    if (r.sandbox) {  // teleporter jump
        ctx.sandbox = r.sandbox;
        ctx.career = ctx.sandbox.get();
    } else if (r.mode == "menu" && ctx.career != ctx.home_career) {
        log_line("Teleporter: back to the player's career");
        ctx.career = ctx.home_career;
    }
    if (r.mode == "menu") {
        ctx.net.reset();
        return std::make_unique<MenuMode>(ctx, r);
    }
    if (r.mode == "net") return std::make_unique<NetWaitMode>(ctx);
    if (r.mode == "race") {
        ModeRequest race = r;
        race.track = track;
        if (race.event.empty()) race.event = ctx.options.event;
        if (race.car.empty()) race.car = ctx.options.car;
        if (!race.from_menu && !race.career && !ctx.options.car2.empty()) race.second = SecondPlayer{ctx.options.car2};
        return load_race(ctx, race);
    }
    if (r.mode == "track") return std::make_unique<TrackViewer>(ctx, track);
    if (r.mode == "car") return std::make_unique<CarViewer>(ctx);
    if (r.mode == "movie") return std::make_unique<MovieMode>(ctx, r);
    if (r.mode == "disclaimer") return std::make_unique<DisclaimerMode>(ctx, r);
    throw std::runtime_error("Unbekannter Modus " + r.mode);
}

namespace {

class Clock {
public:
    double seconds() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count(); }

private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};

// "median/95 % below" of a list of times, the list gets sorted.
std::string median_and_95(std::vector<double>& ms) {
    std::sort(ms.begin(), ms.end());
    char text[48];
    std::snprintf(text, sizeof text, "%.3f/%.3f", ms[ms.size() / 2], ms[ms.size() * 95 / 100]);
    return text;
}

void sleep_ms(int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

// false for a language whose text table is only a placeholder.
bool has_texts(const std::string& data_dir, const GameLanguage& language) {
    try {
        const std::string path = path_join(data_dir, std::string("Languages\\") + language.name + ".bin");
        if (frontend::LanguageTable::load(ChunkFile::load(path)).filled()) return true;
        log_line("Language: %s.bin has no texts, taking English", language.name);
        return false;
    } catch (const std::exception& e) {
        log_line("Language: %s", e.what());  // no game folder: the first mode says what is missing
        return true;
    }
}

std::unique_ptr<Mode> first_mode(Context& ctx, LoadingPage& loading, bool skip_intro) {
    const Options& opt = ctx.options;
    const auto start = [&](const ModeRequest& r) {
        loading.show_before(r);
        return make_mode(ctx, r);
    };
    // -event-id: ohne Menü und Filme ins Karriererennen.
    if (career_direct(opt)) return start(start_career_direct(ctx));
    if (net_play_wanted(opt)) return start({"net", opt.track, opt.reverse, false});
    // -movie spielt einen Film, sonst läuft vor dem Menü der Vorspann, wenn skip_intro aus ist. Danach Menü.
    const bool intro = !skip_intro && (opt.mode.empty() || opt.mode == "menu");
    if (!opt.movie.empty() || intro) {
        ModeRequest menu{"menu", "", false, false};
        menu.splash = opt.movie.empty();
        const ModeRequest r = opt.movie.empty() ? intro_request(opt.data_dir, ctx.language, menu)
                                                : with_movies(opt.data_dir, ctx.language, {opt.movie}, menu);
        if (r.mode != "menu") return start(r);
    }
    if (!opt.mode.empty()) return start({opt.mode, opt.track, opt.reverse, false});
    try {
        return start({"menu", "", false, false});
    } catch (const std::exception& e) {
        // Normaler Start: das Spiel beginnt im Menü, ohne Menü gibt es eine Fehlermeldung. Der Rückfall aufs Rennen
        // ist eine Prüfhilfe und gilt nur mit -debug (Debug nur, wenn man es so startet).
        if (!opt.debug) {
            const GameFolderCheck check = check_game_folder(opt.data_dir);
            if (check.ok) throw;
            throw std::runtime_error(game_folder_problem(check.missing));
        }
        log_line("Menü geht nicht (%s), -debug: starte das Rennen", e.what());
        return start({"race", opt.track, opt.reverse, false});
    }
}

// Wechsel in einen anderen Modus. Der alte wird vorher zerstört (Stadt, Texturen), damit nicht beide im
// Speicher liegen. Scheitert ein Rennen aus dem Menü (Daten fehlen), geht es zurück ins Menü.
std::unique_ptr<Mode> switch_mode(Context& ctx, LoadingPage& loading, std::unique_ptr<Mode> current,
                                  const ModeRequest& r) {
    const std::string from = current->name();
    loading.show_before(r);
    current.reset();
    try {
        return make_mode(ctx, r);
    } catch (const std::exception& e) {
        log_line("Wechsel %s -> %s gescheitert: %s", from.c_str(), r.mode.c_str(), e.what());
        if (r.mode == "menu" || career_direct(ctx.options) || ctx.options.autopilot) throw;
        return make_mode(ctx, {"menu", "", false, false});
    }
}

// NFSU_GL_PROFILE: a mean hides stutter, so also say how the frames spread and how many miss 60 fps.
void log_frame_distribution(std::vector<float> ms) {
    constexpr float kSixtyFps = 1000.0f / 60;
    std::sort(ms.begin(), ms.end());
    const auto late = ms.end() - std::upper_bound(ms.begin(), ms.end(), kSixtyFps);
    log_line(
        "Frame times: median %.1f ms, 95 %% below %.1f ms, 99 %% below %.1f ms, longest %.1f ms, %d of %d over %.1f ms",
        ms[ms.size() / 2], ms[ms.size() * 95 / 100], ms[ms.size() * 99 / 100], ms.back(), int(late), int(ms.size()),
        kSixtyFps);
}

int run(int argc, char** argv) {
    int exit_code = 0;
    log_open(program_file("nfsu.log"));  // vor den Optionen, damit auch ihre Fehler im Log stehen
    log_line("%s", program_line(NFSU_VERSION).c_str());
    const Options opt = parse_options(argc, argv);
    log_line("nfsu: Spielverzeichnis %s, Modus %s", opt.data_dir.c_str(),
             opt.mode.empty() ? "(Standard)" : opt.mode.c_str());
    log_line("%s", game_data_line(opt.data_dir).c_str());
    log_start_step("settings");

    const std::string ini = program_file("nfsu.ini");
    Settings settings = effective_settings(opt, ini);
    log_line("Intro-Filme: %s", settings.skip_intro ? "übersprungen (skip_intro)" : "an");
    const std::string installed = installed_language();
    const GameLanguage& picked = pick_language(opt.data_dir, settings.language, installed);
    const GameLanguage& language = has_texts(opt.data_dir, picked) ? picked : game_languages().front();
    log_line("Language: %s (setting %s, registry %s)", language.name, settings.language.c_str(),
             installed.empty() ? "-" : installed.c_str());
    // Autopilot: harte Speichergrenze wie bei den Tests (NFSU_TEST_MEM_MB, 0 schaltet ab). Sie gilt je Prozess auch für
    // ffmpeg, und x264 (-preset slow) braucht bei vielen Kernen mehr als 1,5 GB: mit 1,5 GB endete die Aufnahme mit
    // "Cannot allocate memory" (#3929).
    if (opt.autopilot) re::limit_memory("NFSU_TEST_MEM_MB", opt.record_path.empty() ? 1536 : 4096);
    // Der Autopilot spielt vom Programmstart an: Vorspann an, außer mit -skipintro.
    if (opt.autopilot) settings.skip_intro = opt.skip_intro == 1;
    log_start_step("window");
    Display display(settings.display, opt.background || opt.showcase, ini);
    int win_w = 0, win_h = 0;
    display.initial_size(win_w, win_h);
    const bool recording = !opt.record_path.empty();
    settings.display.width = win_w;  // OPTIONS zeigt die Größe, die gilt, auch ohne Eintrag in der ini
    settings.display.height = win_h;
    // Zuschauen: erst unsichtbar anlegen, dann ohne Fokus auf die Kachel (im Hintergrundmodus bleibt es hinten).
    const bool watched = opt.showcase && !opt.background && !nfsu::background_mode();
    Window window("Need for Speed Underground (nfsu)", win_w, win_h, !watched);
    if (watched) {
        window.set_spectator(true);
        const std::vector<int>& t = opt.showcase_window;
        if (t.size() == 4)
            window.show_tile(t[0], t[1], t[2], t[3]);
        else
            window.show_tile(40, 40, win_w, win_h);
        window.take_resized();
    }
    // Die Aufnahme zeichnet in ihrer eigenen Größe, das Fenster bleibt versteckt.
    if (recording) settings.display.width = Recorder::kWidth, settings.display.height = Recorder::kHeight;
    // Autopilot ohne Bild (kein Zusehen, keine Aufnahme, kein -shot): läuft auch, wenn Direct3D 9 bei gesperrtem
    // Bildschirm kein Gerät hergibt (#3741).
    const bool unseen = opt.autopilot && !watched && !recording && opt.shot_path.empty();
    log_start_step("graphics device");
    Device device(window.handle(), recording ? Recorder::kWidth : window.width(),
                  recording ? Recorder::kHeight : window.height(),
                  {unseen ? WithoutGpu::NullDevice : WithoutGpu::Fail, settings.display.renderer, settings.display.look,
                   settings.display.reflections, settings.display.vsync});
    fx::ConsoleGamma console_gamma;
    log_line("Renderer: %s, look: %s, reflections: %s, gamma: %s", render::backend_name(device.get()->backend()),
             render::look_name(device.get()->look()), render::reflections_name(device.get()->reflections()),
             render::gamma_name(settings.display.gamma));
    std::string startup_notice;
    const render::DeviceStartup& startup = device.startup();
    if (startup.fell_back) {
        const bool renderer_from_cli = !opt.renderer.empty();
        if (!renderer_from_cli) {
            settings.display.renderer = render::Backend::Auto;
            display.set_renderer(render::Backend::Auto);
        }
        const std::string notice = std::string("The selected renderer (") + render::backend_label(startup.preferred) +
                                   ") could not be started" +
                                   (startup.reason.empty() ? std::string() : " (" + startup.reason + ")") + ". " +
                                   render::backend_label(startup.used) + " is used instead." +
                                   (renderer_from_cli ? " The renderer setting in nfsu.ini was left unchanged."
                                                      : " The renderer setting has been reset to Automatic.");
        log_line("Renderer: %s", notice.c_str());
        if (display.may_capture_mouse() && !nfsu::background_mode()) startup_notice = notice;
    }
    display.open(window, device);
    // Runs that press their keys themselves ignore the mouse of whoever sits in front.
    window.ignore_mouse(!display.may_capture_mouse() || opt.autopilot || opt.autodrive || !opt.keys.empty());
    log_start_step("sound");
    // nach dem Fenster: wird vor ihm zerstört
    GameAudio audio(
        window.handle(), opt.data_dir, language.name,
        {opt.mute || (opt.background && !opt.showcase_sound && !recording), recording, !opt.showcase_nomusic});
    std::unique_ptr<Recorder> recorder;
    if (recording) recorder = std::make_unique<Recorder>(opt.record_path, *audio.mixer());
    audio.set_volumes(settings.options);
    audio.open_music_folder(settings.music_folder);
    audio.set_songs(settings.options);
    restore_snapshot(opt);
    std::unique_ptr<CareerStore> career = CareerStore::open(opt);
    Context ctx{opt, window, device, audio, display, career.get(), opt.keys, settings, language};
    ctx.home_career = career.get();
    ctx.startup_notice = startup_notice;
    // Hidden runs and -showcase do not read nfsu.ini: there a profile keeps its options as they were saved.
    if (career && career->profiles && !opt.background && !opt.showcase)
        career->profiles->set_ini_options(settings.options);
    std::unique_ptr<AutopilotGlue> pilot;
    if (opt.autopilot) {
        pilot = std::make_unique<AutopilotGlue>(opt);
        ctx.pad = &pilot->pad();
    }
    // Internes Menü (F10): nie im Hintergrundmodus, im Autopiloten, Zuschauen und bei -turbo.
    // NFSU_OPEN_MENU=1 (nur zum Prüfen, kein Schalter): erlaubt es auch im Hintergrundlauf und öffnet es gleich.
    // NFSU_MENU_TEST=1 erlaubt es nur, der Test drückt die Menütaste selbst. NFSU_MENU_TEST=cheats also turns the
    // teleporter on, as hidden runs do not read nfsu.ini.
    const bool menu_open_now = std::getenv("NFSU_OPEN_MENU") != nullptr;
    const char* const test_value = std::getenv("NFSU_MENU_TEST");
    const bool menu_test = menu_open_now || test_value != nullptr;
    if (test_value && std::string(test_value) == "cheats") settings.cheats = true;
    const bool played_by_hand = !opt.background && !nfsu::background_mode() && !opt.autopilot && !opt.showcase &&
                                !opt.turbo && opt.shot_path.empty();
    InternalMenu internal_menu(ctx, ini, menu_test || played_by_hand);
    if (menu_open_now) internal_menu.open();
    PerfOverlay perf(ctx, ini, played_by_hand && !recording);
    LoadingPage loading(ctx, played_by_hand && !recording);
    log_start_step("first screen");
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks): der unique_ptr besitzt den Modus
    std::unique_ptr<Mode> mode = first_mode(ctx, loading, settings.skip_intro);

    // -fixed-dt: Simulationszeit statt Uhrzeit, damit Läufe mit -shot Bild für Bild gleich sind.
    Clock wall_clock;
    double simulated = 0;
    auto time_now = [&]() { return opt.fixed_dt > 0 ? simulated : wall_clock.seconds(); };
    FrameClock frame_clock(time_now(), opt.time_scale);  // die eine Zeitquelle (core/frame_clock.h)
    // Zuschauen: feste Schritte wie im kopflosen Lauf, so viele wie die Uhr mal -showcase-speed verlangt, dann ein
    // Bild.
    constexpr float kShowStep = 1.0f / 60;
    constexpr double kShowEnd = 10;  // s nach dem Ende, in denen "fertig" stehen bleibt (re-playbook Abschnitt 31)
    float show_due = 0;
    bool reported = false;
    double done_at = 0;
    bool paused = false;
    int dropped = 0;  // Bilder, die der Aufnahme fehlen
    const char* prof_env = std::getenv("NFSU_GL_PROFILE");
    const bool profile_frames = prof_env && *prof_env && std::string(prof_env) != "0";
    std::vector<float> profile_ms;                                      // every frame, for the distribution
    std::vector<double> profile_update, profile_draw, profile_present;  // ms per frame
    log_start_step("game running");
    while (mode && window.pump_messages()) {
        const auto frame_start = std::chrono::steady_clock::now();
        // Aufnahme: ohne Gerät (Bildschirm gesperrt, Fernsitzung weg) steht das Spiel, sonst liefe es
        // weiter und dem Video fehlte das Stück.
        if (recorder) {
            const bool lost = device.lost();
            if (lost != paused)
                log_line(lost ? "Aufnahme: kein Grafikgerät, Spiel und Aufnahme stehen" : "Aufnahme: Gerät wieder da");
            paused = lost;
            if (lost) {
                sleep_ms(50);
                continue;
            }
        }
        if (opt.fixed_dt > 0) simulated += opt.fixed_dt;
        const double now = time_now();
        // -speed: Zeitraffer für Prüfläufe.
        const float dt = frame_clock.step(now);
        if (opt.quit_after > 0 && now > opt.quit_after) break;
        if (window.take_fullscreen_toggle()) {  // Alt+Enter
            display.toggle(window, device);
            settings.display = display.settings();  // OPTIONS zeigt Modus und Größe, die gelten
        }
        if (display.pending()) {  // OPTIONS: Fenstermodus oder Größe geändert
            display.apply_request(window, device);
            settings.display = display.settings();
        }
        if (window.take_resized() && !recorder) device.resize(window.width(), window.height());

        // Ein Schritt des Spiels, beim Zuschauen mehrere je Bild.
        int steps = 1;
        float step = dt;
        if (opt.showcase) {
            show_due = (std::min)(show_due + dt * opt.showcase_speed, 30 * kShowStep);
            steps = int(show_due / kShowStep);
            show_due -= float(steps) * kShowStep;
            step = kShowStep;
        }
        ctx.now = now;
        if (ctx.net) ctx.net->update(now);
        const bool menu_open = internal_menu.frame(dt);  // offen: das Spiel steht
        if (menu_open) steps = 0;
        std::optional<ModeRequest> next = internal_menu.take_jump();  // Teleporter
        perf.update(menu_open);
        for (int i = 0; i < steps && !next; ++i) {
            if (pilot) pilot->frame(ctx, *mode, step);
            mode->update(step);
            next = mode->take_request();
        }
        audio.update(dt);
        window.set_own_pointer(mode->draws_pointer() && !menu_open);
        if (menu_open) window.take_mouse();  // clicks in the internal menu do not reach the game
        window.set_mouse_capture(display.may_capture_mouse() && mode->captures_mouse() && !menu_open);
        if (pilot && pilot->done()) {
            if (!reported)
                exit_code = pilot->finish(), reported = true, done_at = recorder ? simulated : wall_clock.seconds();
            // Aufnahme: das Ende noch kurz stehen lassen (Spielzeit).
            if (recorder && simulated - done_at < 3) {
            } else
                // Zuschauen: "fertig" eine Weile zeigen (echte Zeit, nicht -showcase-speed), dann selbst beenden; mit
                // -showcase-hold bleibt das Fenster, bis es geschlossen wird.
                if (!watched || (!opt.showcase_hold && wall_clock.seconds() - done_at >= kShowEnd)) break;
        }
        if (next) {
            if (next->mode == "quit") break;
            mode = switch_mode(ctx, loading, std::move(mode), *next);
            if (pilot) pilot->mode_changed();
            frame_clock.jump(time_now());  // die eine Stelle für Sprünge
            continue;
        }

        const auto update_end = std::chrono::steady_clock::now();

        // -turbo: nicht zeichnen (kein Present, kein Warten auf VSync); nur die letzten Bilder vor -shot, damit
        // Zustände, die erst beim Zeichnen entstehen (Unschärfe, Spiegelung), gefüllt sind.
        if (opt.turbo && (opt.shot_path.empty() || now < opt.shot_at - 4 * opt.fixed_dt)) continue;

        // Verlorenes Gerät (Alt-Tab, Vollbild): begin_frame holt es zurück, sobald es geht.
        if (!device.begin_frame(mode->clear_color())) {
            if (recorder) ++dropped;
            sleep_ms(50);
            continue;
        }
        mode->draw();
        internal_menu.draw(device.get(), device.width(), device.height());
        if (pilot && (opt.showcase || recorder)) pilot->draw(device.get(), device.width(), device.height());
        if (settings.display.gamma == render::Gamma::Console) console_gamma.apply(*device.get());
        perf.draw(*device.get());  // after everything, the gamma too: it is no part of the picture of the game
        const auto draw_end = std::chrono::steady_clock::now();
        device.end_frame(!recorder);
        perf.presented();
        if (profile_frames) {
            profile_ms.push_back(std::chrono::duration<float, std::milli>(draw_end - frame_start).count());
            // Present apart from drawing: on Windows it waits for the screen (VSync).
            using Ms = std::chrono::duration<double, std::milli>;
            profile_update.push_back(Ms(update_end - frame_start).count());
            profile_draw.push_back(Ms(draw_end - update_end).count());
            profile_present.push_back(Ms(std::chrono::steady_clock::now() - draw_end).count());
        }
        if (recorder) recorder->frame(device);
        if (!opt.shot_path.empty() && now >= opt.shot_at) {
            log_line("Bild %s (Modus %s): %s", opt.shot_path.c_str(), mode->name(),
                     device.save_screenshot(opt.shot_path) ? "gespeichert" : "FEHLER");
            break;
        }
    }
    if (!profile_draw.empty()) {
        log_line("Frame profile: %u frames, update %s, draw %s, present %s ms (median/95 %%)",
                 unsigned(profile_draw.size()), median_and_95(profile_update).c_str(),
                 median_and_95(profile_draw).c_str(), median_and_95(profile_present).c_str());
        log_frame_distribution(profile_ms);
    }
    if (opt.turbo) log_line("Turbo: %.1f s Spielzeit in %.1f s", simulated * opt.time_scale, wall_clock.seconds());
    if (pilot && !reported) exit_code = pilot->finish();
    if (recorder && !recorder->finish() && exit_code == 0) exit_code = 1;
    if (dropped > 60) {  // mehr als eine Sekunde: das Video hat ein Loch, der Lauf gilt nicht
        log_line("Aufnahme: %d Bilder fehlen im Video", dropped);
        exit_code = 1;
    }
    display.save(window);
    log_line("nfsu: beendet");
    return exit_code;
}

}  // namespace
}  // namespace nfsu::app

int guarded_main(int argc, char** argv) {
    try {
        return nfsu::app::run(argc, argv);
    } catch (const std::exception& e) {
        nfsu::log_line("Fehler: %s", e.what());
        // Automatische Läufe (-shot, -quit) dürfen nie mit einem modalen Fenster hängen bleiben:
        // nur Log (nfsu.log neben der Exe) und Exit-Code 1.
        bool automated = nfsu::background_mode();
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            if (a.find("shot") != std::string::npos || a.find("quit") != std::string::npos) automated = true;
        }
        if (!automated) nfsu::show_error_box("nfsu", e.what());
        return 1;
    }
}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return guarded_main(__argc, __argv);
}
#else
int main(int argc, char** argv) {
    return guarded_main(argc, argv);
}
#endif
