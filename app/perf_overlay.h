#pragma once
// The performance display of all rebuilds (anvil re/perf.h) in this game: Ctrl+F11, the latency of a network game and
// the small picture on top of the finished frame.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "gfx/gfx_device.h"
#include "gfx/sprite.h"
#include "mode.h"
#include "re/perf.h"

namespace nfsu::app {

class PerfOverlay {
public:
    // allowed false: hidden, automated and recorded runs, whose pictures must not show it. NFSU_PERF_TEST =
    // small | detailed (only for checking, no switch) shows it there too.
    PerfOverlay(Context& ctx, std::string ini_path, bool allowed);

    // Every frame: the key and what the network knows.
    void update(bool menu_open);
    // Over the finished back buffer, right before end_frame.
    void draw(GfxDevice& device);
    // A frame is on the screen.
    void presented() { display_.frame(); }

private:
    void store_level();
    void report_network();

    Context& ctx_;
    std::string ini_path_;
    re::perf::Display display_;
    bool key_down_ = false;
    std::vector<std::string> peers_;  // as the display knows them
    std::unique_ptr<gfx::SpriteRenderer> sprite_;
    std::unique_ptr<render::Texture> texture_;
    uint32_t revision_ = 0;  // of the picture in texture_
};

}  // namespace nfsu::app
