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
#include <optional>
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
#ifdef _WIN32
#include "re/os.h"  // elsewhere it has the same key names as platform/os.h
#endif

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

// NFSU_GL_PROFILE: how long update, drawing and present take, per frame.
class FrameProfile {
public:
    using Time = std::chrono::steady_clock::time_point;

    FrameProfile() {
        const char* const value = std::getenv("NFSU_GL_PROFILE");
        on_ = value && *value && std::string(value) != "0";
    }

    void add(Time start, Time update_end, Time draw_end) {
        if (!on_) return;
        ms_.push_back(std::chrono::duration<float, std::milli>(draw_end - start).count());
        // Present apart from drawing: on Windows it waits for the screen (VSync).
        using Ms = std::chrono::duration<double, std::milli>;
        update_.push_back(Ms(update_end - start).count());
        draw_.push_back(Ms(draw_end - update_end).count());
        present_.push_back(Ms(std::chrono::steady_clock::now() - draw_end).count());
    }

    void log() {
        if (draw_.empty()) return;
        log_line("Frame profile: %u frames, update %s, draw %s, present %s ms (median/95 %%)", unsigned(draw_.size()),
                 median_and_95(update_).c_str(), median_and_95(draw_).c_str(), median_and_95(present_).c_str());
        log_distribution();
    }

private:
    // A mean hides stutter, so also say how the frames spread and how many miss 60 fps.
    void log_distribution() {
        constexpr float kSixtyFps = 1000.0f / 60;
        std::sort(ms_.begin(), ms_.end());
        const auto late = ms_.end() - std::upper_bound(ms_.begin(), ms_.end(), kSixtyFps);
        log_line(
            "Frame times: median %.1f ms, 95 %% below %.1f ms, 99 %% below %.1f ms, longest %.1f ms, %d of %d over "
            "%.1f "
            "ms",
            ms_[ms_.size() / 2], ms_[ms_.size() * 95 / 100], ms_[ms_.size() * 99 / 100], ms_.back(), int(late),
            int(ms_.size()), kSixtyFps);
    }

    bool on_ = false;
    std::vector<float> ms_;  // every frame, for the distribution
    std::vector<double> update_, draw_, present_;
};

// What the frames of a run work with besides the context.
struct RunTools {
    InternalMenu& internal_menu;
    PerfOverlay& perf;
    LoadingPage& loading;
    fx::ConsoleGamma& console_gamma;
    AutopilotGlue* pilot = nullptr;
    Recorder* recorder = nullptr;
    bool watched = false;  // -showcase in a window of its own
};

// The frames of a run until the window closes or the run ends: steps of the game, jumps to another mode, pictures.
// -fixed-dt: simulated time instead of the clock, so that runs with -shot are the same picture for picture.
class FrameLoop {
public:
    FrameLoop(Context& ctx, const RunTools& tools) : ctx_(ctx), opt_(ctx.options), tools_(tools) {}

    // The exit code. mode stays with the caller: it goes after the window settings are saved, as it always did.
    int play(std::unique_ptr<Mode>& mode);

private:
    struct Steps {
        int count = 1;
        float length = 0;  // s
    };

    double time_now() const { return opt_.fixed_dt > 0 ? simulated_ : wall_clock_.seconds(); }
    bool device_lost();
    void follow_display();
    std::optional<ModeRequest> update(Mode& mode, double now, float dt);
    bool picture(Mode& mode, double now, FrameProfile::Time frame_start);
    Steps game_steps(float dt);
    void update_pointer(const Mode& mode, bool menu_open);
    bool pilot_ends_run();
    bool draw(Mode& mode);
    int finish();

    Context& ctx_;
    const Options& opt_;
    RunTools tools_;
    Clock wall_clock_;
    double simulated_ = 0;
    FrameClock frame_clock_{time_now(), opt_.time_scale};  // the one source of time (core/frame_clock.h)
    float show_due_ = 0;                                   // s of game the showcase still owes
    bool reported_ = false;
    double done_at_ = 0;
    bool paused_ = false;
    int dropped_ = 0;  // pictures missing in the recording
    int exit_code_ = 0;
    FrameProfile profile_;
};

int FrameLoop::play(std::unique_ptr<Mode>& mode) {
    log_start_step("game running");
    while (mode && ctx_.window.pump_messages()) {
        const auto frame_start = std::chrono::steady_clock::now();
        if (ctx_.window.take_close_request() && !mode->request_close()) break;
        if (tools_.recorder && device_lost()) {
            sleep_ms(50);
            continue;
        }
        if (opt_.fixed_dt > 0) simulated_ += opt_.fixed_dt;
        const double now = time_now();
        const float dt = frame_clock_.step(now);  // -speed: time lapse for check runs
        if (opt_.quit_after > 0 && now > opt_.quit_after) break;
        follow_display();

        const std::optional<ModeRequest> next = update(*mode, now, dt);
        if (tools_.pilot && tools_.pilot->done() && pilot_ends_run()) break;
        if (next) {
            if (next->mode == "quit") break;
            mode = switch_mode(ctx_, tools_.loading, std::move(mode), *next);
            if (tools_.pilot) tools_.pilot->mode_changed();
            frame_clock_.jump(time_now());  // the one place for jumps
            continue;
        }
        if (picture(*mode, now, frame_start)) break;
    }
    return finish();
}

// The steps of the game in this frame, sound and mouse. Returns the jump to another mode the internal menu or the mode
// asks for.
std::optional<ModeRequest> FrameLoop::update(Mode& mode, double now, float dt) {
    Steps steps = game_steps(dt);
    ctx_.now = now;
    if (ctx_.net) ctx_.net->update(now);
    const bool menu_open = tools_.internal_menu.frame(dt);  // open: the game stands still
    if (menu_open) steps.count = 0;
    std::optional<ModeRequest> next = tools_.internal_menu.take_jump();  // teleporter
    tools_.perf.update(menu_open);
    for (int i = 0; i < steps.count && !next; ++i) {
        if (tools_.pilot) tools_.pilot->frame(ctx_, mode, steps.length);
        mode.update(steps.length);
        next = mode.take_request();
    }
    ctx_.audio.update(dt);
    update_pointer(mode, menu_open);
    return next;
}

// Draws and presents the picture of this frame and hands it to the recording. true when the run ends: the -shot
// picture is saved.
bool FrameLoop::picture(Mode& mode, double now, FrameProfile::Time frame_start) {
    const FrameProfile::Time update_end = std::chrono::steady_clock::now();
    // -turbo: no drawing (no present, no wait for VSync); only the last pictures before -shot, so that states that
    // only come from drawing (blur, reflection) are filled.
    if (opt_.turbo && (opt_.shot_path.empty() || now < opt_.shot_at - 4 * opt_.fixed_dt)) return false;
    if (!draw(mode)) {
        if (tools_.recorder) ++dropped_;
        sleep_ms(50);
        return false;
    }
    const FrameProfile::Time draw_end = std::chrono::steady_clock::now();
    ctx_.device.end_frame(!tools_.recorder);
    tools_.perf.presented();
    profile_.add(frame_start, update_end, draw_end);
    if (tools_.recorder) tools_.recorder->frame(ctx_.device);
    const bool shot_due = !opt_.shot_path.empty() && now >= opt_.shot_at;
    if (!shot_due) return false;
    log_line("Bild %s (Modus %s): %s", opt_.shot_path.c_str(), mode.name(),
             ctx_.device.save_screenshot(opt_.shot_path) ? "gespeichert" : "FEHLER");
    return true;
}

// Recording: without a device (screen locked, remote session gone) the game stands still, else it would run on and
// the piece would be missing in the video.
bool FrameLoop::device_lost() {
    const bool lost = ctx_.device.lost();
    if (lost != paused_)
        log_line(lost ? "Aufnahme: kein Grafikgerät, Spiel und Aufnahme stehen" : "Aufnahme: Gerät wieder da");
    paused_ = lost;
    return lost;
}

void FrameLoop::follow_display() {
    Window& window = ctx_.window;
    Display& display = ctx_.display;
    if (window.take_fullscreen_toggle()) {  // Alt+Enter
        display.toggle(window, ctx_.device);
        ctx_.settings.display = display.settings();  // OPTIONS shows the mode and size that hold
    }
    if (display.pending()) {  // OPTIONS: window mode or size changed
        display.apply_request(window, ctx_.device);
        ctx_.settings.display = display.settings();
    }
    if (window.take_resized() && !tools_.recorder) ctx_.device.resize(window.width(), window.height());
}

// One step of the game per picture. Watching: fixed steps as in the hidden run, as many as the clock times
// -showcase-speed asks for, then a picture.
FrameLoop::Steps FrameLoop::game_steps(float dt) {
    constexpr float kShowStep = 1.0f / 60;
    if (!opt_.showcase) return {1, dt};
    show_due_ = (std::min)(show_due_ + dt * opt_.showcase_speed, 30 * kShowStep);
    const int count = int(show_due_ / kShowStep);
    show_due_ -= float(count) * kShowStep;
    return {count, kShowStep};
}

void FrameLoop::update_pointer(const Mode& mode, bool menu_open) {
    Window& window = ctx_.window;
    window.set_own_pointer(mode.draws_pointer() && !menu_open);
    if (menu_open) window.take_mouse();  // clicks in the internal menu do not reach the game
    window.set_mouse_capture(ctx_.display.may_capture_mouse() && mode.captures_mouse() && !menu_open);
}

// The autopilot is through. A recording keeps the end a moment longer (game time). Watching shows "done" for a while
// (real time, not -showcase-speed), then ends by itself; with -showcase-hold the window stays until it is closed.
bool FrameLoop::pilot_ends_run() {
    constexpr double kShowEnd = 10;  // s after the end that "done" stays (re-playbook section 31)
    if (!reported_)
        exit_code_ = tools_.pilot->finish(), reported_ = true,
        done_at_ = tools_.recorder ? simulated_ : wall_clock_.seconds();
    if (tools_.recorder && simulated_ - done_at_ < 3) return false;
    return !tools_.watched || (!opt_.showcase_hold && wall_clock_.seconds() - done_at_ >= kShowEnd);
}

// false while the device is lost (Alt-Tab, full screen): begin_frame takes it back as soon as it can.
bool FrameLoop::draw(Mode& mode) {
    Device& device = ctx_.device;
    if (!device.begin_frame(mode.clear_color())) return false;
    mode.draw();
    tools_.internal_menu.draw(device.get(), device.width(), device.height());
    if (tools_.pilot && (opt_.showcase || tools_.recorder))
        tools_.pilot->draw(device.get(), device.width(), device.height());
    if (ctx_.settings.display.gamma == render::Gamma::Console) tools_.console_gamma.apply(*device.get());
    tools_.perf.draw(*device.get());  // after everything, the gamma too: it is no part of the picture of the game
    return true;
}

int FrameLoop::finish() {
    profile_.log();
    if (opt_.turbo) log_line("Turbo: %.1f s Spielzeit in %.1f s", simulated_ * opt_.time_scale, wall_clock_.seconds());
    if (tools_.pilot && !reported_) exit_code_ = tools_.pilot->finish();
    if (tools_.recorder && !tools_.recorder->finish() && exit_code_ == 0) exit_code_ = 1;
    if (dropped_ > 60) {  // more than a second: the video has a hole, the run does not count
        log_line("Aufnahme: %d Bilder fehlen im Video", dropped_);
        exit_code_ = 1;
    }
    return exit_code_;
}

const GameLanguage& choose_language(const Options& opt, const Settings& settings) {
    const std::string installed = installed_language();
    const GameLanguage& picked = pick_language(opt.data_dir, settings.language, installed);
    const GameLanguage& language = has_texts(opt.data_dir, picked) ? picked : game_languages().front();
    log_line("Language: %s (setting %s, registry %s)", language.name, settings.language.c_str(),
             installed.empty() ? "-" : installed.c_str());
    return language;
}

// Watching: made invisible first, then put on its tile without the focus (in background mode it stays behind).
void show_watched_window(Window& window, const std::vector<int>& tile, int width, int height) {
    window.set_spectator(true);
    if (tile.size() == 4)
        window.show_tile(tile[0], tile[1], tile[2], tile[3]);
    else
        window.show_tile(40, 40, width, height);
    window.take_resized();
}

// The renderer that was chosen did not start: the setting goes back to Automatic unless it came from the command line.
// Returns the notice for the menu, empty when there is nobody to read it.
std::string renderer_fallback(const Options& opt, Settings& settings, Display& display,
                              const render::DeviceStartup& startup) {
    if (!startup.fell_back) return {};
    const bool renderer_from_cli = !opt.renderer.empty();
    if (!renderer_from_cli) {
        settings.display.renderer = render::Backend::Auto;
        display.set_renderer(render::Backend::Auto);
    }
    std::string notice = std::string("The selected renderer (") + render::backend_label(startup.preferred) +
                         ") could not be started" +
                         (startup.reason.empty() ? std::string() : " (" + startup.reason + ")") + ". " +
                         render::backend_label(startup.used) + " is used instead." +
                         (renderer_from_cli ? " The renderer setting in nfsu.ini was left unchanged."
                                            : " The renderer setting has been reset to Automatic.");
    log_line("Renderer: %s", notice.c_str());
    if (display.may_capture_mouse() && !nfsu::background_mode()) return notice;
    return {};
}

// NFSU_MENU_TEST=1 only allows the internal menu, the test presses the menu key itself. NFSU_MENU_TEST=cheats also
// turns the teleporter on, as hidden runs do not read nfsu.ini.
bool menu_test_run(Settings& settings) {
    const char* const test_value = std::getenv("NFSU_MENU_TEST");
    if (test_value && std::string(test_value) == "cheats") settings.cheats = true;
    return test_value != nullptr;
}

// Internal menu (F10), performance overlay and loading page: never in background mode, in the autopilot, when
// watching and with -turbo.
bool by_hand(const Options& opt) {
    return !opt.background && !nfsu::background_mode() && !opt.autopilot && !opt.showcase && !opt.turbo &&
           opt.shot_path.empty();
}

// Sound off: -mute, or a hidden run that neither -showcase-sound nor a recording asks to hear.
bool sound_muted(const Options& opt, bool recording) {
    return opt.mute || (opt.background && !opt.showcase_sound && !recording);
}

// -autopilot: it plays through a pad of its own.
std::unique_ptr<AutopilotGlue> start_autopilot(const Options& opt, Context& ctx) {
    if (!opt.autopilot) return nullptr;
    auto pilot = std::make_unique<AutopilotGlue>(opt);
    ctx.pad = &pilot->pad();
    return pilot;
}

int run(const std::vector<std::string>& arguments) {
    log_open(program_file("nfsu.log"));  // before the options, so that their errors are in the log too
    log_line("%s", program_line(NFSU_VERSION).c_str());
    const Options opt = parse_options(arguments);
    log_line("nfsu: Spielverzeichnis %s, Modus %s", opt.data_dir.c_str(),
             opt.mode.empty() ? "(Standard)" : opt.mode.c_str());
    log_line("%s", game_data_line(opt.data_dir).c_str());
    log_start_step("settings");

    const std::string ini = program_file("nfsu.ini");
    Settings settings = effective_settings(opt, ini);
    log_line("Intro-Filme: %s", settings.skip_intro ? "übersprungen (skip_intro)" : "an");
    const GameLanguage& language = choose_language(opt, settings);
    // Autopilot: a hard memory limit as for the tests (NFSU_TEST_MEM_MB, 0 turns it off). It holds per process for
    // ffmpeg too, and x264 (-preset slow) needs more than 1.5 GB with many cores: with 1.5 GB the recording ended with
    // "Cannot allocate memory" (#3929).
    if (opt.autopilot) re::limit_memory("NFSU_TEST_MEM_MB", opt.record_path.empty() ? 1536 : 4096);
    // The autopilot plays from the program start: the intro on, unless -skipintro.
    if (opt.autopilot) settings.skip_intro = opt.skip_intro == 1;
    log_start_step("window");
    Display display(settings.display, opt.background || opt.showcase, ini);
    int win_w = 0, win_h = 0;
    display.initial_size(win_w, win_h);
    const bool recording = !opt.record_path.empty();
    settings.display.width = win_w;  // OPTIONS shows the size that holds, also without an entry in the ini
    settings.display.height = win_h;
    const bool watched = opt.showcase && !opt.background && !nfsu::background_mode();
    Window window("Need for Speed Underground (nfsu)", win_w, win_h, !watched);
    if (watched) show_watched_window(window, opt.showcase_window, win_w, win_h);
    // The recording draws in its own size, the window stays hidden.
    if (recording) settings.display.width = Recorder::kWidth, settings.display.height = Recorder::kHeight;
    // Autopilot without a picture (nobody watching, no recording, no -shot): runs also when Direct3D 9 gives no device
    // while the screen is locked (#3741).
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
    const std::string startup_notice = renderer_fallback(opt, settings, display, device.startup());
    display.open(window, device);
    // Runs that press their keys themselves ignore the mouse of whoever sits in front.
    window.ignore_mouse(!display.may_capture_mouse() || opt.autopilot || opt.autodrive || !opt.keys.empty());
    log_start_step("sound");
    // after the window: it is destroyed before it
    GameAudio audio(window.handle(), opt.data_dir, language.name,
                    {sound_muted(opt, recording), recording, !opt.showcase_nomusic});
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
    const std::unique_ptr<AutopilotGlue> pilot = start_autopilot(opt, ctx);
    // NFSU_OPEN_MENU=1 (only for checks, no switch): allows the internal menu in a hidden run too and opens it at once.
    const bool menu_open_now = std::getenv("NFSU_OPEN_MENU") != nullptr;
    const bool menu_test = menu_test_run(settings) || menu_open_now;
    const bool played_by_hand = by_hand(opt);
    InternalMenu internal_menu(ctx, ini, menu_test || played_by_hand);
    if (menu_open_now) internal_menu.open();
    PerfOverlay perf(ctx, ini, played_by_hand && !recording);
    LoadingPage loading(ctx, played_by_hand && !recording);
    log_start_step("first screen");
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks): the unique_ptr owns the mode
    std::unique_ptr<Mode> mode = first_mode(ctx, loading, settings.skip_intro);

    FrameLoop frames(ctx, {internal_menu, perf, loading, console_gamma, pilot.get(), recorder.get(), watched});
    const int exit_code = frames.play(mode);
    display.save(window);
    log_line("nfsu: beendet");
    return exit_code;
}

}  // namespace
}  // namespace nfsu::app

int guarded_main(const std::vector<std::string>& arguments) {
    try {
        return nfsu::app::run(arguments);
    } catch (const std::exception& e) {
        nfsu::log_line("Fehler: %s", e.what());
        // Automatische Läufe (-shot, -quit) dürfen nie mit einem modalen Fenster hängen bleiben:
        // nur Log (nfsu.log neben der Exe) und Exit-Code 1.
        bool automated = nfsu::background_mode();
        for (const std::string& a : arguments)
            if (a.find("shot") != std::string::npos || a.find("quit") != std::string::npos) automated = true;
        if (!automated) nfsu::show_error_box("nfsu", e.what());
        return 1;
    }
}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return guarded_main(re::command_line());
}
#else
int main(int argc, char** argv) {
    return guarded_main(std::vector<std::string>(argv + 1, argv + argc));
}
#endif
