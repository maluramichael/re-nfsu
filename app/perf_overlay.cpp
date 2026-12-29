#include "perf_overlay.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "config/settings.h"
#include "core/log.h"
#include "display.h"
#include "gfx/draw_helpers.h"
#include "net_play.h"
#include "platform/os.h"
#include "platform/window.h"

namespace nfsu::app {

PerfOverlay::PerfOverlay(Context& ctx, std::string ini_path, bool allowed) : ctx_(ctx), ini_path_(std::move(ini_path)) {
    if (const char* test = std::getenv("NFSU_PERF_TEST")) {
        ctx_.settings.performance_display = re::perf::level_from(test);
        allowed = true;
    }
    display_.set_allowed(allowed);
}

void PerfOverlay::update(bool menu_open) {
    display_.set_level(ctx_.settings.performance_display);
    display_.set_corner(ctx_.settings.performance_corner);
    const bool down = ctx_.window.key_down(re::perf::kKey);
    // With the F10 menu open its own row changes the level.
    if (down && !key_down_ && !menu_open && display_.key(re::perf::kKey, ctx_.window.key_down(VK_CONTROL)))
        store_level();
    key_down_ = down;
    report_network();
}

void PerfOverlay::store_level() {
    ctx_.settings.performance_display = display_.level();
    if (!ctx_.display.may_capture_mouse()) return;  // automated run: write nothing
    Settings file;
    load_settings(ini_path_, file);
    file.performance_display = display_.level();
    if (!save_settings(ini_path_, file)) log_line("Performance display: %s is not writable", ini_path_.c_str());
}

void PerfOverlay::report_network() {
    if (!ctx_.net) {
        if (!peers_.empty()) display_.no_network();
        peers_.clear();
        return;
    }
    const netrace::NetGame& game = ctx_.net->game();
    const auto& players = game.players();
    std::vector<std::string> now;
    for (size_t i = 0; i < players.size(); ++i) {
        // A player is only connected to the host, the host to everyone but itself.
        const bool linked = game.is_host() ? i != net::kHostPlayer : i == net::kHostPlayer;
        const std::optional<netrace::NetPlayer>& player = players[i];
        if (!linked || !player || player->gone) continue;
        std::string name = player->name;
        if (std::find(now.begin(), now.end(), name) != now.end()) name += " " + std::to_string(i);
        display_.peer(name, game.round_trip_ms(i).value_or(-1));
        now.push_back(std::move(name));
    }
    for (const std::string& old : peers_)
        if (std::find(now.begin(), now.end(), old) == now.end()) display_.drop_peer(old);
    peers_ = std::move(now);
    const net::Traffic t = game.traffic();
    display_.packets(t.sent, t.received, static_cast<std::int64_t>(t.lost));
}

void PerfOverlay::draw(GfxDevice& device) {
    const re::perf::Image* image = display_.image(device.width(), device.height());
    if (!image) return;
    if (!texture_ || int(texture_->width()) != image->width || int(texture_->height()) != image->height) {
        render::TextureDesc desc;
        desc.width = uint32_t(image->width);
        desc.height = uint32_t(image->height);
        desc.mip_levels = 1;
        desc.format = render::Format::BGRA8;
        desc.dynamic = true;
        texture_ = device.create_texture(desc);
        if (!texture_) return;  // the game goes on without the display
        revision_ = 0;
    }
    if (revision_ != image->revision) {
        const render::TextureData data = texture_->lock(0);
        if (!data.bits) return;
        for (int y = 0; y < image->height; ++y)
            std::memcpy(static_cast<uint8_t*>(data.bits) + size_t(y) * size_t(data.pitch),
                        image->pixels + size_t(y) * size_t(image->width), size_t(image->width) * sizeof(uint32_t));
        texture_->unlock(0);
        revision_ = image->revision;
    }
    if (!sprite_) sprite_ = std::make_unique<gfx::SpriteRenderer>(device, true, gfx::SpriteMode::Texture);
    // -0.5: texel to pixel centres (Direct3D 9).
    const float x0 = float(image->x) - 0.5f, y0 = float(image->y) - 0.5f;
    const float x1 = x0 + float(image->width * image->scale), y1 = y0 + float(image->height * image->scale);
    constexpr uint32_t kWhite = 0xffffffffu;
    const gfx::SpriteVertex quad[4] = {{x0, y0, 0, 1, kWhite, 0, 0},
                                       {x1, y0, 0, 1, kWhite, 1, 0},
                                       {x0, y1, 0, 1, kWhite, 0, 1},
                                       {x1, y1, 0, 1, kWhite, 1, 1}};
    const render::StateSnapshot saved = device.save_state();
    sprite_->draw(texture_.get(), gfx::clamp_sampler(render::Filter::Point),
                  {quad, 4, render::PrimitiveTopology::TriangleStrip});
    device.restore_state(saved);
}

}  // namespace nfsu::app
