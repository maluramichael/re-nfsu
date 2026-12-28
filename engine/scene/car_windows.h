#pragma once
// The panes of a car and their textures by stage of damage. CarRenderInfo 0x56a130 enters a key for each pane, 0x56ca60
// sets its texture: WINDOW and WINDOW_DAMAGE0..2, for the second group WINDOW2 and WINDOW2_DAMAGE0..2.
#include <array>
#include <cstdint>
#include <optional>

#include "scene/car_damage.h"

namespace nfsu {

struct GlassLook {
    uint32_t texture = 0;
    bool translucent = false;
    bool alpha_test = false;
};
using GlassLooks = std::array<GlassLook, 4>;  // by stage

struct WindowPane {
    BreakablePart window = BreakablePart::WindowFront;
    bool second_group = false;

    uint32_t texture(int stage) const;  // name hash
};

// Pane that a texture key of a car solid stands for.
std::optional<WindowPane> window_pane(uint32_t texture_key);

// A mesh group of a car piece that is a pane.
struct PaneLooks {
    size_t group = 0;  // index in CarPiece::looks
    BreakablePart window = BreakablePart::WindowFront;
    GlassLooks stages;
};

}  // namespace nfsu
