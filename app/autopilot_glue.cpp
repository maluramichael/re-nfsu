#include "autopilot_glue.h"

#include <windows.h>

#include <cstdlib>
#include <cstring>

#include "career_store.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/model.h"
#include "platform/window.h"

namespace nfsu::app {
namespace {

constexpr int kOverlayWidth = 256, kOverlayHeight = 32;  // Textur: Zweierpotenzen

autopilot::Settings settings_of(const Options& opt) {
    autopilot::Settings s;
    s.difficulty = opt.difficulty;
    // NFSU_PLAY_TO: Teilstrecke bis zu diesem Event (tools/autopilot.ps1).
    if (const char* to = std::getenv("NFSU_PLAY_TO")) s.play_to = uint32_t(std::atoi(to));
    if (opt.over_power != 1.0f || opt.over_grip != 1.0f) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "Über-Auto Leistung x%.2g, Griff x%.2g", opt.over_power, opt.over_grip);
        s.helps = buf;
        s.help_count = 1;
    }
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
    if (held_) {
        // Erst loslassen, die nächste Taste frühestens im Bild danach.
        ctx.window.inject_key(held_, false);
        held_ = 0;
        return;
    }
    autopilot::Scene scene;
    mode.observe(scene);
    if (ctx.career) {
        scene.career = ctx.career->career.get();
        scene.run = ctx.career->run.get();
    }
    const autopilot::Input in = pilot_.update(scene, dt);
    if (const uint32_t event = pilot_.take_event_start()) snapshot(ctx, event);
    if (in.typed) ctx.window.inject_char(in.typed);
    if (in.key) held_ = virtual_key(*in.key);
    if (in.escape) held_ = VK_ESCAPE;
    if (held_) ctx.window.inject_key(held_, true);
}

// Kopie des Spielstands, wie er vor dem Event gespeichert ist: Ausgangspunkt für Teilstrecken (NFSU_PLAY_FROM).
void AutopilotGlue::snapshot(const Context& ctx, uint32_t event) const {
    if (!ctx.career || !ctx.career->profiles || ctx.career->profiles->current().empty()) return;
    const std::string save = ctx.career->profiles->save_path(ctx.career->profiles->current());
    const std::string folder = path_join(ctx.options.profile_dir, "snapshots");
    CreateDirectoryA(folder.c_str(), nullptr);
    CopyFileA(save.c_str(), path_join(folder, "before-" + std::to_string(event) + ".txt").c_str(), FALSE);
}

int AutopilotGlue::finish() {
    if (!reported_) log_line("%s", pilot_.summary().c_str());
    reported_ = true;
    return pilot_.failed() ? 2 : pilot_.done() ? 0 : 3;  // 3: vorzeitig beendet (Fenster zu, -quit)
}

void AutopilotGlue::draw(IDirect3DDevice9* device) {
    try {
        if (!surface_) surface_ = std::make_unique<VideoSurface>(device, kOverlayWidth, kOverlayHeight);
    } catch (const std::exception&) {
        return;
    }
    const std::string text = pilot_.overlay();
    if (text != shown_) {
        // Text mit GDI in eine Bitmap, die dann in die Textur kommt.
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = kOverlayWidth;
        info.bmiHeader.biHeight = -kOverlayHeight;  // oben nach unten
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HDC dc = CreateCompatibleDC(nullptr);
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap) {
            DeleteDC(dc);
            return;
        }
        HGDIOBJ before = SelectObject(dc, bitmap);
        SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        // "Ü" und Co. liegen im Text nicht vor; TextOutA reicht.
        TextOutA(dc, 8, 8, text.c_str(), int(text.size()));
        GdiFlush();
        uint8_t* pixels = nullptr;
        int pitch = 0;
        if (surface_->lock(pixels, pitch)) {
            for (int y = 0; y < kOverlayHeight; ++y)
                std::memcpy(pixels + y * pitch, static_cast<const uint8_t*>(bits) + y * kOverlayWidth * 4,
                            size_t(kOverlayWidth) * 4);
            surface_->unlock();
            shown_ = text;
        }
        SelectObject(dc, before);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
    setup_fixed_function(device);
    surface_->draw({8, 8, float(kOverlayWidth), float(kOverlayHeight)});
}

}  // namespace nfsu::app
