#include "internal_menu.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <exception>
#include <utility>

#include "career_store.h"
#include "config/bindings.h"
#include "config/menu_entries.h"
#include "core/log.h"
#include "display.h"
#include "game_audio.h"
#include "gfx/video_surface.h"
#include "mode.h"
#include "platform/window.h"

namespace nfsu::app {
namespace {

constexpr int kCanvas = 512;  // Textur: Zweierpotenz, quadratisch
constexpr int kScale = 3;     // Maßstab von Menu::draw: Breite 160 * 3 = 480, Zeile (char_h + 2) * 3 = 18
constexpr int kCharHeight = 4;
constexpr float kRepeatDelay = 0.45f;  // s bis zur ersten Wiederholung einer gehaltenen Taste
constexpr float kRepeatRate = 0.08f;   // s zwischen zwei Wiederholungen
constexpr COLORREF kPanel = RGB(16, 16, 24);

COLORREF rgb_of(std::uint32_t argb) {
    return RGB((argb >> 16) & 255, (argb >> 8) & 255, argb & 255);
}

}  // namespace

InternalMenu::InternalMenu(Context& ctx, std::string ini_path, bool allowed)
    : ctx_(ctx), ini_path_(std::move(ini_path)), menu_(internal_menu_entries(), internal_menu_hooks()) {
    menu_.set_allowed(allowed);
    // Aktion "Save career now" im Reiter Saves.
    re::menu::Hooks hooks = internal_menu_hooks();
    hooks.act = [this](const char* id) {
        if (std::strcmp(id, "save_career") == 0 && ctx_.career) ctx_.career->save();
    };
    menu_ = re::menu::Menu(internal_menu_entries(), hooks);
    menu_.set_allowed(allowed);
}

InternalMenu::~InternalMenu() = default;

bool InternalMenu::menu_key_pressed() const {
    for (const int vk : ctx_.settings.options.menu_key.keys)
        if (vk && ctx_.window.key_down(vk) && !down_[size_t(vk)]) return true;
    return false;
}

void InternalMenu::open() {
    menu_.load(settings_store(ctx_.settings));
    menu_.open();
    if (!menu_.is_open()) return;
    opened_with_.clear();
    for (const re::menu::Entry& e : internal_menu_entries()) opened_with_.push_back(menu_.value(e.id));
    escape_closes_ = ctx_.window.escape_closes();
    ctx_.window.set_escape_closes(false);  // Escape gehört dem Menü
    drawn_.clear();
}

void InternalMenu::close() {
    if (!menu_.is_open()) return;
    menu_.close();
    ctx_.window.set_escape_closes(escape_closes_);
    apply(opened_with_);
}

// Geändertes in die laufenden Einstellungen und in die ini. Die ini bekommt nur Zeilen, die sich gegenüber dem Öffnen
// geändert haben, damit Schalter der Kommandozeile (-res, -skipintro) nicht dauerhaft werden.
void InternalMenu::apply(const std::vector<int>& before) {
    menu_.save(settings_store(ctx_.settings));
    ctx_.audio.set_volumes(ctx_.settings.options);
    ctx_.display.request(ctx_.settings.display);
    if (!ctx_.display.may_capture_mouse()) return;  // automatischer Lauf: nichts schreiben
    Settings file;
    load_settings(ini_path_, file);
    re::menu::Menu persisted(internal_menu_entries(), internal_menu_hooks());
    persisted.load(settings_store(file));
    bool changed = false;
    const std::vector<re::menu::Entry>& entries = internal_menu_entries();
    for (size_t i = 0; i < entries.size() && i < before.size(); ++i) {
        if (entries[i].key == nullptr || menu_.value(entries[i].id) == before[i]) continue;
        persisted.set(entries[i].id, menu_.value(entries[i].id));
        changed = true;
    }
    if (!changed) return;
    persisted.save(settings_store(file));
    if (!save_settings(ini_path_, file)) log_line("Menü: %s nicht schreibbar", ini_path_.c_str());
}

InternalMenu::Keys InternalMenu::read_edges(float dt) {
    // Flanken und Wiederholung einer gehaltenen Taste in diesem Bild.
    Keys edge{};
    for (int vk = 1; vk < 255; ++vk) {
        const auto k = size_t(vk);
        if (!ctx_.window.key_down(vk)) {
            held_[k] = 0;
            continue;
        }
        held_[k] += dt;
        if (!down_[k]) {
            edge[k] = true;
            held_[k] = 0;
        } else if (held_[k] > kRepeatDelay) {
            edge[k] = true;
            held_[k] -= kRepeatRate;
        }
    }
    return edge;
}

void InternalMenu::handle_keys(const Keys& edge) {
    using re::menu::Nav;
    if (menu_.capturing()) {
        if (edge[VK_ESCAPE]) {
            menu_.nav(Nav::Back);  // bricht das Belegen ab
            return;
        }
        for (int vk = 1; vk < 255; ++vk)
            if (edge[size_t(vk)] && is_bindable_key(vk) && menu_.capture(vk)) return;
        return;
    }
    if (edge[VK_UP]) menu_.nav(Nav::Up);
    if (edge[VK_DOWN]) menu_.nav(Nav::Down);
    if (edge[VK_LEFT]) menu_.nav(Nav::Left);
    if (edge[VK_RIGHT]) menu_.nav(Nav::Right);
    if (edge[VK_PRIOR]) menu_.nav(Nav::PrevTab);
    if (edge[VK_NEXT] || edge[VK_TAB]) menu_.nav(Nav::NextTab);
    if (edge[VK_RETURN]) menu_.nav(Nav::Activate);
    if (edge[VK_ESCAPE] || edge[VK_BACK]) close();
}

bool InternalMenu::frame(float dt) {
    const Keys edge = read_edges(dt);
    const bool toggle = menu_key_pressed();
    const bool was_open = menu_.is_open();
    if (!was_open) {
        if (toggle) open();
    } else if (toggle && !menu_.capturing()) {
        close();
    } else {
        handle_keys(edge);
    }
    for (int vk = 1; vk < 255; ++vk) down_[size_t(vk)] = ctx_.window.key_down(vk);
    // Was im Menü getippt und losgelassen wurde, gehört dem Spiel nicht (sonst bestätigt das Schließen mit Enter dort).
    if (was_open || menu_.is_open()) {
        ctx_.window.forget_releases();
        ctx_.window.take_chars();
    }
    return menu_.is_open();
}

void InternalMenu::draw_into_bitmap() {
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = kCanvas;
    info.bmiHeader.biHeight = -kCanvas;  // oben nach unten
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
    HFONT font = CreateFontA(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, "Arial");
    HGDIOBJ old_font = SelectObject(dc, font ? static_cast<HGDIOBJ>(font) : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    const RECT all = {0, 0, kCanvas, kCanvas};
    HBRUSH background = CreateSolidBrush(kPanel);
    FillRect(dc, &all, background);
    DeleteObject(background);

    re::menu::Canvas canvas;
    canvas.char_h = kCharHeight;
    canvas.fill = [dc](int x, int y, int w, int h, std::uint32_t argb) {
        const RECT r = {x, y, x + w, y + h};
        HBRUSH brush = CreateSolidBrush(rgb_of(argb));
        FillRect(dc, &r, brush);
        DeleteObject(brush);
    };
    canvas.text = [dc](int x, int y, const std::string& text, std::uint32_t argb) {
        SetTextColor(dc, rgb_of(argb));
        TextOutA(dc, x, y, text.c_str(), int(text.size()));
    };
    canvas.text_width = [dc](const std::string& text) {
        SIZE size = {};
        GetTextExtentPoint32A(dc, text.c_str(), int(text.size()), &size);
        return int(size.cx);
    };
    menu_.draw(canvas, kCanvas, kCanvas, kScale);
    GdiFlush();
    uint8_t* pixels = nullptr;
    int pitch = 0;
    if (surface_->lock(pixels, pitch)) {
        for (int y = 0; y < kCanvas; ++y)
            std::memcpy(pixels + y * pitch, static_cast<const uint8_t*>(bits) + y * kCanvas * 4, size_t(kCanvas) * 4);
        surface_->unlock();
    }
    SelectObject(dc, old_font);
    if (font) DeleteObject(font);
    SelectObject(dc, before);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

void InternalMenu::draw(IDirect3DDevice9* device, int screen_w, int screen_h) {
    if (!menu_.is_open()) return;
    try {
        if (!surface_) surface_ = std::make_unique<VideoSurface>(device, kCanvas, kCanvas);
    } catch (const std::exception&) {
        return;
    }
    // Zustand als Text: gezeichnet wird nur, wenn er sich ändert.
    std::string state =
        std::to_string(menu_.tab()) + ":" + std::to_string(menu_.row()) + ":" + (menu_.capturing() ? "c" : "-");
    for (const re::menu::Entry& e : internal_menu_entries()) state += "," + std::to_string(menu_.value(e.id));
    if (state != drawn_) {
        draw_into_bitmap();
        drawn_ = state;
    }
    // Mindestens 1 : 1, bei großem Fenster größer (Kantenlänge etwa 85 % der Höhe).
    const float side = (std::max)(float(kCanvas), float(screen_h) * 0.85f);
    surface_->draw({(float(screen_w) - side) / 2, (float(screen_h) - side) / 2, side, side});
}

}  // namespace nfsu::app
