#include "menu_mode.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "core/log.h"
#include "display.h"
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
    else if (name == "customize") out = MenuKey::Customize;
    else return false;
    return true;
}

}  // namespace

MenuMode::MenuMode(Context& ctx)
    : ctx_(ctx), menu_(ctx.device.get(), ctx.options.data_dir), car_textures_(ctx.device.get()), border_(ctx.device.get()) {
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
    update_car(dt);
    if (auto r = menu_.take_race_request()) {
        log_line("Menü: Rennen Modus %d, Strecke %d%s", int(r->mode), r->track_id, r->reverse ? ", rückwärts" : "");
        ModeRequest next;
        next.mode = "race";
        next.track = std::to_string(r->track_id);
        next.reverse = r->reverse;
        next.from_menu = true;
        next.event = event_name(r->mode);
        next.car = r->car;
        next.has_levels = true;
        next.levels = r->levels;
        request(next);
    }
}

// Autowahl: das gewählte Auto laden (Serienlack, Serienrad) und langsam drehen.
void MenuMode::update_car(float dt) {
    const frontend::FrontEndFlow& flow = menu_.flow();
    if (!flow.shows_car() || flow.car().empty()) return;
    car_yaw_ += dt * 0.4f;
    if (flow.car() == car_name_ && car_) return;
    try {
        if (!catalog_) {
            catalog_ = std::make_unique<CarCatalog>(ctx_.options.data_dir);
            catalog_->upload_textures(car_textures_);
        }
        car_ = std::make_unique<CarModel>(ctx_.device.get(), car_textures_, assemble_car(*catalog_, flow.car()));
    } catch (const std::exception& e) {
        log_line("Menü: Auto %s nicht ladbar (%s)", flow.car().c_str(), e.what());
        car_.reset();
    }
    car_name_ = flow.car();
}

// Das ganze Menü (Auto und FEng) liegt im 4:3-Rechteck der Oberfläche, außen die Ränder (BorderFill).
void MenuMode::draw() {
    IDirect3DDevice9* d3d = ctx_.device.get();
    const int sw = ctx_.device.width(), sh = ctx_.device.height();
    const ScreenRect ui = ctx_.display.ui_rect(ctx_.device);
    if (menu_.flow().shows_car() && car_) {
        // Viewport = sichtbarer Teil des Rechtecks. Ragt es über (aufgerundeter Faktor), wird mittig beschnitten:
        // gleiche Brennweite, Sichtwinkel im Verhältnis sichtbar/ganz kleiner.
        const float x0 = std::max(ui.x, 0.0f), y0 = std::max(ui.y, 0.0f);
        const float vw = std::min(ui.x + ui.w, float(sw)) - x0, vh = std::min(ui.y + ui.h, float(sh)) - y0;
        const D3DVIEWPORT9 vp = {DWORD(x0), DWORD(y0), DWORD(vw), DWORD(vh), 0, 1};
        d3d->SetViewport(&vp);
        const float fov = 2.0f * std::atan(std::tan(0.45f) * vh / ui.h);
        const float distance = 6.0f;
        const Vec3 eye = {std::cos(car_yaw_) * distance, std::sin(car_yaw_) * distance, 1.6f};
        CarScene scene;
        scene.view = Mat4::look_at(eye, {0, 0, 0.6f}, {0, 0, 1});
        scene.projection = Mat4::perspective(fov, vw / vh, 0.1f, 100.0f);
        scene.lighting = CarLightingScene::FrontEnd;  // Lichttabelle 0x6f3e18, Schatten _SHADOWFE
        car_->draw(d3d, car_textures_, scene, CarPose{});
        d3d->SetVertexShader(nullptr);
        d3d->SetPixelShader(nullptr);
        const D3DVIEWPORT9 full = {0, 0, DWORD(sw), DWORD(sh), 0, 1};
        d3d->SetViewport(&full);
    }
    menu_.draw(ui);
    border_.draw(ui, sw, sh, ctx_.display.settings().blur_borders);
}

}  // namespace nfsu::app
