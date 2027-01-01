#include "loading_page.h"

#include <cstdlib>
#include <exception>
#include <string>

#include "career_store.h"
#include "core/file.h"
#include "core/log.h"
#include "display.h"
#include "frontend/feng_renderer.h"
#include "frontend/loading_screen.h"
#include "fx/console_gamma.h"
#include "gfx/border_fill.h"
#include "gfx/device.h"
#include "gfx/texture_cache.h"

namespace nfsu::app {
namespace {

constexpr int kNitrousPath = 4;  // of UpgradeSpec

// event is one of the names of -event (options.h).
QuickRaceMode quick_race_mode(const std::string& event) {
    if (event == "sprint") return QuickRaceMode::Sprint;
    if (event == "knockout") return QuickRaceMode::LapKnockout;
    if (event == "freerun") return QuickRaceMode::FreeRun;
    if (event == "drag") return QuickRaceMode::Drag;
    if (event == "drift") return QuickRaceMode::Drift;
    return QuickRaceMode::Circuit;
}

}  // namespace

struct LoadingPage::Drawing {
    explicit Drawing(const Context& ctx)
        : screen(ctx.options.data_dir, ctx.language.name),
          textures(ctx.device.get()),
          renderer(ctx.device.get()),
          border(ctx.device.get()) {
        textures.add_all(screen.images());
    }

    frontend::LoadingScreen screen;
    TextureCache textures;
    frontend::FengRenderer renderer;
    BorderFill border;
    fx::ConsoleGamma gamma;
};

namespace {

// A test sets it to get every page as a picture there.
std::string shot_folder() {
    const char* const folder = std::getenv("NFSU_LOADING_SHOT");
    return folder ? utf8_argument(folder) : std::string();
}

}  // namespace

LoadingPage::LoadingPage(Context& ctx, bool player_watches)
    : ctx_(ctx), shot_folder_(shot_folder()), enabled_(player_watches || !shot_folder_.empty()) {}

LoadingPage::~LoadingPage() = default;

void LoadingPage::show_before(const ModeRequest& next) {
    if (!enabled_) return;
    if (next.mode == "race") {
        // Only on the way from the menu. A race after a race (next stage, restart) keeps the page without a tip.
        draw(loaded_ == Loaded::Track ? nullptr : choose_tip(next));
        loaded_ = Loaded::Track;
        return;
    }
    if (loaded_ == Loaded::Track || (next.mode == "menu" && loaded_ == Loaded::Nothing)) draw(nullptr);
    if (next.mode == "menu") loaded_ = Loaded::FrontEnd;
}

const frontend::LoadingTipPage* LoadingPage::choose_tip(const ModeRequest& race) {
    const CareerStore* store = race.sandbox ? race.sandbox.get() : ctx_.career;
    if (race.career && store && store->career && store->run) {
        frontend::CareerTipFacts facts;
        facts.nitrous_level = race.levels[kNitrousPath];
        facts.can_customize = store->career->status(5) == EventStatus::Won;
        facts.has_rankings = store->career->status(6) == EventStatus::Won;
        tips_.mark_for_career(store->run->event(), facts);
    } else {
        const QuickRaceMode mode = race.series ? QuickRaceMode::SeveralTracks
                                               : quick_race_mode(race.event.empty() ? ctx_.options.event : race.event);
        tips_.mark_for_quick_race(mode, race.levels[kNitrousPath]);
    }
    return tips_.choose();
}

void LoadingPage::draw(const frontend::LoadingTipPage* tip) {
    try {
        if (!drawing_) drawing_ = std::make_unique<Drawing>(ctx_);
    } catch (const std::exception& e) {
        log_line("Loading page: %s", e.what());
        enabled_ = false;  // the game goes on without it
        return;
    }
    Drawing& d = *drawing_;
    Device& device = ctx_.device;
    d.screen.show(tip);
    if (!device.begin_frame(color_xrgb(0, 0, 0))) return;
    const ScreenRect ui = ctx_.display.ui_rect(device);
    d.renderer.draw(d.screen.player(), {&d.textures, &d.screen.fonts(), &d.screen.language()}, ui);
    d.border.draw(ui, device.width(), device.height(), ctx_.display.settings().blur_borders);
    if (ctx_.settings.display.gamma == render::Gamma::Console) d.gamma.apply(*device.get());
    device.end_frame();
    log_line("Loading page: %s", tip ? tip->picture : "no tip");
    if (shot_folder_.empty()) return;
    const std::string file = path_join(shot_folder_, "loading_" + std::to_string(++pages_) + ".bmp");
    if (!device.save_screenshot(file)) log_line("Loading page: %s cannot be written", file.c_str());
}

}  // namespace nfsu::app
