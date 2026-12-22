#include "autopilot_glue.h"

#include <algorithm>
#include <cmath>

#include <cstdlib>
#include <cstring>

#include "career_store.h"
#include "core/file.h"
#include "core/log.h"
#include "game/race_simulation.h"
#include "gfx/model.h"
#include "platform/os.h"
#include "platform/window.h"
#ifdef _WIN32
#include "gdi_bitmap_win32.h"
#endif

namespace nfsu::app {
namespace {

constexpr int kOverlayWidth = 512, kOverlayHeight = 128;  // Textur: Zweierpotenzen
[[maybe_unused]] constexpr int kPad = 12;                 // Rand im Textfeld, Pixel bei 1080 Zeilen

// Der Schritt in Worten: Film, Menübildschirm, Fahrt (mit Rennart), Pause, Auswertung.
std::string step_of(const autopilot::Scene& scene) {
    if (scene.movie) return "Film";
    if (scene.pause) return "Pause";
    if (scene.results) return "Auswertung";
    if (scene.menu) {
        using frontend::Screen;
        switch (scene.menu->screen()) {
            case Screen::Profile:
                return "Profil";
            case Screen::MainMenu:
                return "Hauptmenü";
            case Screen::UgExplained:
                return "Karriere: Einführung";
            case Screen::UgChooseCar:
                return "Karriere: Autowahl";
            case Screen::UgMenu:
                return "Karriere";
            case Screen::UgMap:
                return "Karriere: Karte";
            case Screen::UgBriefing:
                return "Karriere: Briefing";
            case Screen::UgShop:
                return "Karriere: Teile";
            case Screen::UgMagazine:
                return "Karriere: Magazin";
            case Screen::Credits:
                return "Abspann";
            default:
                return std::string("Menü ") + frontend::screen_name(scene.menu->screen());
        }
    }
    if (!scene.race) return "Laden";
    if (!scene.run) return "Fahrt";
    static const char* const mode_names[] = {"Circuit", "Drag", "Sprint", "Drift", "Time Trial", "Knockout"};
    const uint32_t mode = scene.run->event().mode;
    std::string text = mode < 6 ? mode_names[mode] : "Rennen";
    if (scene.run->stage_count() > 1)
        text += " " + std::to_string(scene.run->stage_index() + 1) + "/" + std::to_string(scene.run->stage_count());
    return text + ": Fahrt";
}

autopilot::Settings settings_of(const Options& opt) {
    autopilot::Settings s;
    s.difficulty = opt.difficulty;
    s.play_to = uint32_t(opt.autopilot_to);
    if (opt.over_power != 1.0f || opt.over_grip != 1.0f) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "Über-Auto Leistung x%.2g, Griff x%.2g", opt.over_power, opt.over_grip);
        s.helps = buf;
        if (!opt.over_car_given) {
            std::snprintf(buf, sizeof(buf), " (Drift x%.2g)", autopilot_car(DriveMode::Drift).grip);
            s.helps += buf;
        }
        s.help_count = 1;
    }
    if (!opt.record_path.empty()) s.pace = 4, s.watch_films = true;
    return s;
}

int virtual_key(frontend::MenuKey key) {
    // Reihenfolge von frontend::MenuKey (frontend/menu_input.h).
    static const int kCodes[] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, 'C', 'D', 'Q'};
    return kCodes[static_cast<int>(key)];
}

}  // namespace

AutopilotGlue::AutopilotGlue(const Options& options) : pilot_(settings_of(options)) {}

void AutopilotGlue::frame(Context& ctx, const Mode& mode, float dt) {
    autopilot::Scene scene;
    mode.observe(scene);
    if (ctx.career) {
        scene.career = ctx.career->career.get();
        scene.run = ctx.career->run.get();
    }
    step_ = step_of(scene);
    watch_roll(scene, dt);
    watch_jump_camera(scene);
    if (held_) {
        // Erst loslassen, die nächste Taste frühestens im Bild danach.
        ctx.window.inject_key(held_, false);
        held_ = 0;
        return;
    }
    const autopilot::Input in = pilot_.update(scene, dt);
    if (const uint32_t event = pilot_.take_event_start()) {
        event_ = event;
        snapshot(ctx, event);
    }
    if (in.typed) ctx.window.inject_char(in.typed);
    if (in.key) held_ = virtual_key(*in.key);
    if (in.escape) held_ = VK_ESCAPE;
    if (held_) ctx.window.inject_key(held_, true);
}

void AutopilotGlue::watch_roll(const autopilot::Scene& scene, float dt) {
    video_ += dt;
    const bool driving = scene.race && !scene.pause;
    const bool ended = driving ? roll_.update(*scene.race->racer(0).vehicle, video_) : roll_.finish();
    if (!ended) return;
    const RollSpot& s = roll_.spot();
    log_line("Rolle: Event %u, Video %d:%04.1f, %.0f Grad, %.1f s, %.0f km/h", event_, int(s.start) / 60,
             std::fmod(double(s.start), 60.0), s.peak, s.end - s.start, s.speed * 3.6f);
}

void AutopilotGlue::watch_jump_camera(const autopilot::Scene& scene) {
    const bool on = scene.jump_camera && !scene.pause;
    if (on == (jump_since_ >= 0)) return;
    if (on) {
        jump_since_ = video_;
        return;
    }
    log_line("Sprungkamera: Event %u, Video %d:%04.1f, %.1f s", event_, int(jump_since_) / 60,
             std::fmod(jump_since_, 60.0), video_ - jump_since_);
    jump_since_ = -1;
}

// Kopie des Spielstands, wie er vor dem Event gespeichert ist: Ausgangspunkt für Teilstrecken (NFSU_PLAY_FROM).
void AutopilotGlue::snapshot(const Context& ctx, uint32_t event) const {
    if (!ctx.career || !ctx.career->profiles || ctx.career->profiles->current().empty()) return;
    const std::string save = ctx.career->profiles->save_path(ctx.career->profiles->current());
    const std::string folder = path_join(ctx.options.profile_dir, "snapshots");
    make_directory(folder);
    copy_file(save, path_join(folder, "before-" + std::to_string(event) + ".txt"), true);
}

int AutopilotGlue::finish() {
    if (!reported_) log_line("%s", pilot_.summary().c_str());
    reported_ = true;
    return pilot_.failed() ? 2 : pilot_.done() ? 0 : 3;  // 3: vorzeitig beendet (Fenster zu, -quit)
}

void AutopilotGlue::draw(IDirect3DDevice9* device, int screen_w, int screen_h) {
    try {
        if (!surface_) surface_ = std::make_unique<VideoSurface>(device, kOverlayWidth, kOverlayHeight);
    } catch (const std::exception&) {
        return;
    }
#ifdef _WIN32
    const std::string text = pilot_.overlay() + "\n" + step_;
    if (text != shown_) {
        // Text mit GDI in eine Bitmap, die dann in die Textur kommt.
        const GdiBitmap bitmap(kOverlayWidth, kOverlayHeight);
        if (!bitmap.ok()) return;
        HDC dc = bitmap.dc();
        const HFONT font = CreateFontW(-30, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                                       ANTIALIASED_QUALITY, 0, L"Tahoma");
        const HGDIOBJ previous = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        wchar_t wide[256];
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide, 256);
        wide[255] = 0;
        RECT size = {0, 0, 0, 0};
        DrawTextW(dc, wide, -1, &size, DT_CALCRECT | DT_NOPREFIX);
        text_width_ = std::min<int>(size.right + 2 * kPad, kOverlayWidth);
        RECT box = {0, kPad, kOverlayWidth - kPad, kOverlayHeight};
        DrawTextW(dc, wide, -1, &box, DT_RIGHT | DT_NOPREFIX);
        SelectObject(dc, previous);
        DeleteObject(font);
        if (bitmap.upload(*surface_)) shown_ = text;
    }
#else
    // macOS: noch keine Textausgabe für die Anzeige des Autopiloten, die Fläche bleibt leer (nichts wird gezeichnet).
    (void)screen_w;
    (void)screen_h;
    return;
#endif
    // Zwei Zeilen und Rand, oben rechts.
    const float scale = float(screen_h) / 1080.0f;
    const float w = float(text_width_) * scale, h = float(kOverlayHeight) * scale;
    setup_fixed_function(device);
    surface_->draw({float(screen_w) - w - 16 * scale, 16 * scale, w, h},
                   1.0f - float(text_width_) / float(kOverlayWidth));
}

}  // namespace nfsu::app
