#pragma once
// The last step of a frame with gamma = console: every colour channel goes through the curve of a console's output, so
// dark places get darker (docs/console-gamma.md). The original for PC has no such step.
#include <array>
#include <cstdint>
#include <memory>

#include "fx/filter_passes.h"
#include "gfx/multisample.h"
#include "render/device.h"

namespace nfsu::fx {

// What the curve makes of a channel with 8 bits.
[[nodiscard]] std::array<uint8_t, 256> console_gamma_table();

class ConsoleGamma {
public:
    // Bends the colours of the whole back buffer, menus and borders included. Comes after everything else is drawn.
    void apply(render::Device& device);

private:
    void create(render::Device& device);

    std::unique_ptr<FilterPasses> pass_;
    std::unique_ptr<render::Texture> curve_;  // console_gamma_table, 256 x 1
    gfx::ColorTarget frame_;                  // copy of the back buffer, which cannot be read and drawn into at once
    bool failed_ = false;
};

}  // namespace nfsu::fx
