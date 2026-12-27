#include "internal_menu.h"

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
#include "platform/os.h"
#include "platform/text_bitmap.h"
#include "platform/window.h"
#include "teleporter.h"

namespace nfsu::app {
namespace {

constexpr int kCanvas = 512;  // Textur: Zweierpotenz, quadratisch
constexpr int kScale = 3;     // Maßstab von Menu::draw: Breite 160 * 3 = 480, Zeile (char_h + 2) * 3 = 18
constexpr int kCharHeight = 4;
constexpr float kRepeatDelay = 0.45f;  // s bis zur ersten Wiederholung einer gehaltenen Taste
constexpr float kRepeatRate = 0.08f;   // s zwischen zwei Wiederholungen
constexpr std::uint32_t kPanel = 0xFF101018u;

}  // namespace

InternalMenu::InternalMenu(Context& ctx, std::string ini_path, bool allowed)
    : ctx_(ctx), ini_path_(std::move(ini_path)), entries_(internal_menu_entries()), menu_({}, {}) {
    if (allowed && ctx.settings.cheats) {
        try {
            teleporter_ = std::make_unique<Teleporter>(ctx);
            const std::vector<re::menu::Entry> rows = teleporter_->entries();
            entries_.insert(entries_.end(), rows.begin(), rows.end());
        } catch (const std::exception& e) {
            log_line("Menu: no teleporter (%s)", e.what());
        }
    }
    re::menu::Hooks hooks = internal_menu_hooks();
    hooks.act = [this](const char* id) { act(id); };
    menu_ = re::menu::Menu(entries_, hooks);
    menu_.set_allowed(allowed);
}

InternalMenu::~InternalMenu() = default;

bool InternalMenu::menu_key_pressed() const {
    for (const int vk : ctx_.settings.options.menu_key.keys)
        if (vk && ctx_.window.key_down(vk) && !down_[size_t(vk)]) return true;
    return false;
}

bool InternalMenu::closing_key_held() const {
    for (const int vk : ctx_.settings.options.menu_key.keys)
        if (vk && ctx_.window.key_down(vk)) return true;
    return down_[VK_ESCAPE] || down_[VK_BACK] || down_[VK_RETURN];  // Return: it starts a teleporter jump
}

// "Save career now" of the Saves tab and the two jumps of the Teleporter tab.
void InternalMenu::act(const std::string& id) {
    if (id == "save_career" && ctx_.career) ctx_.career->save();
    if (!teleporter_) return;
    try {
        jump_ = teleporter_->jump(id, menu_);
    } catch (const std::exception& e) {
        log_line("Teleporter: %s", e.what());
    }
}

// The chosen row in the log, for testers reporting a problem and for the test that presses the keys.
void InternalMenu::log_selection() {
    const std::vector<const re::menu::Entry*> rows = menu_.rows();
    if (!menu_.is_open() || size_t(menu_.row()) >= rows.size()) return;
    const re::menu::Entry& e = *rows[size_t(menu_.row())];
    std::string line = menu_.tabs()[size_t(menu_.tab())] + " / " + internal_menu_label(e.id);
    if (e.kind != re::menu::Kind::Action) line += " = " + menu_.shown(e);
    if (line == logged_) return;
    log_line("Menu: %s", line.c_str());
    logged_ = std::move(line);
}

void InternalMenu::open() {
    // Without a text backend (Linux) the menu would be a black square that stops the game.
    if (!TextBitmap(1, 1, {"Arial", 15}).ok()) return;
    menu_.load(settings_store(ctx_.settings));
    menu_.open();
    if (!menu_.is_open()) return;
    opened_with_.clear();
    for (const re::menu::Entry& e : entries_) opened_with_.push_back(menu_.value(e.id));
    escape_closes_ = ctx_.window.escape_closes();
    ctx_.window.set_escape_closes(false);  // Escape gehört dem Menü
    drawn_.clear();
    logged_.clear();
    log_selection();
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
    ctx_.audio.set_songs(ctx_.settings.options.songs);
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
    // The rows of the OPTIONS menu belong to the loaded profile, nfsu.ini keeps its values for them.
    const GameOptions ini_options = file.options;
    persisted.save(settings_store(file));
    if (save_options_to_profile(ctx_))
        file.options = ini_options;
    else if (ctx_.home_career && ctx_.home_career->profiles)
        ctx_.home_career->profiles->set_ini_options(file.options);  // for the profile chosen next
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
    log_selection();
    if (jump_ || edge[VK_ESCAPE] || edge[VK_BACK]) close();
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
    // The key that closed the menu stays its own until released, else the screen below sees it as Back.
    closing_ = (was_open || closing_) && !menu_.is_open() && closing_key_held();
    // Was im Menü getippt und losgelassen wurde, gehört dem Spiel nicht (sonst bestätigt das Schließen mit Enter dort).
    if (was_open || closing_ || menu_.is_open()) {
        ctx_.window.forget_releases();
        ctx_.window.take_chars();
    }
    return menu_.is_open() || closing_;
}

void InternalMenu::draw_into_bitmap() {
    TextBitmap bitmap(kCanvas, kCanvas, {"Arial", 15});
    if (!bitmap.ok()) return;
    bitmap.fill({0, 0, kCanvas, kCanvas}, kPanel);
    re::menu::Canvas canvas;
    canvas.char_h = kCharHeight;
    canvas.fill = [&bitmap](int x, int y, int w, int h, std::uint32_t argb) { bitmap.fill({x, y, w, h}, argb); };
    canvas.text = [&bitmap](int x, int y, const std::string& text, std::uint32_t argb) {
        bitmap.text(x, y, text, argb);
    };
    canvas.text_width = [&bitmap](const std::string& text) { return bitmap.text_width(text); };
    menu_.draw(canvas, kCanvas, kCanvas, kScale);
    surface_->upload(bitmap.pixels(), kCanvas, kCanvas);
}

void InternalMenu::draw(GfxDevice* device, int screen_w, int screen_h) {
    if (!menu_.is_open()) return;
    try {
        if (!surface_) surface_ = std::make_unique<VideoSurface>(device, kCanvas, kCanvas);
    } catch (const std::exception&) {
        return;
    }
    // Zustand als Text: gezeichnet wird nur, wenn er sich ändert.
    std::string state =
        std::to_string(menu_.tab()) + ":" + std::to_string(menu_.row()) + ":" + (menu_.capturing() ? "c" : "-");
    for (const re::menu::Entry& e : entries_) state += "," + std::to_string(menu_.value(e.id));
    if (state != drawn_) {
        draw_into_bitmap();
        drawn_ = state;
    }
    // Mindestens 1 : 1, bei großem Fenster größer (Kantenlänge etwa 85 % der Höhe).
    const float side = (std::max)(float(kCanvas), float(screen_h) * 0.85f);
    surface_->draw({(float(screen_w) - side) / 2, (float(screen_h) - side) / 2, side, side});
}

}  // namespace nfsu::app
