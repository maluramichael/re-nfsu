#include "disclaimer_mode.h"

#include "autopilot/autopilot.h"
#include "core/log.h"
#include "display.h"
#include "gfx/device.h"
#include "movie_mode.h"
#include "platform/window.h"

namespace nfsu::app {

ModeRequest intro_request(const std::string& data_dir, const GameLanguage& language, ModeRequest then) {
    ModeRequest notice;
    notice.mode = "disclaimer";
    notice.then = std::make_shared<const ModeRequest>(with_movies(data_dir, language, {"e3_title"}, std::move(then)));
    return with_movies(data_dir, language, {"logo_eng", "thx_logo"}, std::move(notice));
}

DisclaimerMode::DisclaimerMode(Context& ctx, const ModeRequest& request)
    : ctx_(ctx),
      then_(*request.then),
      screen_(ctx.options.data_dir, ctx.language.name),
      textures_(ctx.device.get()),
      renderer_(ctx.device.get()),
      border_(ctx.device.get()) {
    textures_.add_all(screen_.images());
    ctx.window.set_escape_closes(false);
    ctx.window.set_title("nfsu");
    log_line("Disclaimer: shown for %.0f s", frontend::DisclaimerScreen::kSeconds);
}

DisclaimerMode::~DisclaimerMode() {
    ctx_.window.set_escape_closes(true);
}

void DisclaimerMode::update(float dt) {
    if (done_) return;
    // The first step still belongs to loading.
    if (!first_) screen_.update(dt);
    first_ = false;
    if (!screen_.finished()) return;
    done_ = true;
    request(then_);
}

void DisclaimerMode::draw() {
    const ScreenRect ui = ctx_.display.ui_rect(ctx_.device);
    renderer_.draw(screen_.player(), {&textures_, &screen_.fonts(), &screen_.language()}, ui);
    border_.draw(ui, ctx_.device.width(), ctx_.device.height(), ctx_.display.settings().blur_borders);
}

void DisclaimerMode::observe(autopilot::Scene& scene) const {
    scene.movie = true;
}

}  // namespace nfsu::app
