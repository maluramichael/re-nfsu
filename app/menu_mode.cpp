#include "menu_mode.h"

#include <string>
#include <utility>

#include "core/log.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "platform/window.h"

namespace nfsu::app {
namespace {

// Quick-Race-Modus als Rennart wie -event (freie Fahrt und Mehrspieler fahren wie ein Rundkurs).
const char* event_name(frontend::RaceMode m) {
    switch (m) {
        case frontend::RaceMode::Sprint: return "sprint";
        case frontend::RaceMode::LapKnockout: return "knockout";
        case frontend::RaceMode::Drag: return "drag";
        case frontend::RaceMode::Drift: return "drift";
        default: return "circuit";
    }
}

bool parse_key(const std::string& name, frontend::MenuKey& out) {
    using frontend::MenuKey;
    if (name == "up") out = MenuKey::Up;
    else if (name == "down") out = MenuKey::Down;
    else if (name == "left") out = MenuKey::Left;
    else if (name == "right") out = MenuKey::Right;
    else if (name == "accept" || name == "enter") out = MenuKey::Accept;
    else if (name == "back") out = MenuKey::Back;
    else return false;
    return true;
}

}  // namespace

MenuMode::MenuMode(Context& ctx) : ctx_(ctx), menu_(ctx.device.get(), ctx.options.data_dir) {
    keys_ = std::move(ctx.menu_keys);
    ctx.menu_keys.clear();
    ctx.audio.play_menu_music();
    log_line("Menü: Hauptmenü geladen");
}

void MenuMode::press_scripted(float dt) {
    if (next_key_ >= keys_.size()) return;
    key_timer_ -= dt;
    if (key_timer_ > 0) return;
    key_timer_ = 0.8f;
    const std::string& k = keys_[next_key_++];
    frontend::MenuKey key;
    if (!parse_key(k, key)) {
        log_line("Menü: unbekannte Taste '%s' in -keys", k.c_str());
        return;
    }
    log_line("Menü: Taste %s", k.c_str());
    menu_.press(key);
}

void MenuMode::update(float dt) {
    press_scripted(dt);
    menu_.handle_input(ctx_.window);
    menu_.update(dt);
    if (auto r = menu_.take_race_request()) {
        log_line("Menü: Rennen Modus %d, Strecke %d%s", int(r->mode), r->track_id, r->reverse ? ", rückwärts" : "");
        ModeRequest next;
        next.mode = "race";
        next.track = std::to_string(r->track_id);
        next.reverse = r->reverse;
        next.from_menu = true;
        next.event = event_name(r->mode);
        request(next);
    }
}

void MenuMode::draw() { menu_.draw(ctx_.device.width(), ctx_.device.height()); }

}  // namespace nfsu::app
