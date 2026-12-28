#include "scene/car_windows.h"

#include <string>
#include <string_view>

#include "core/hash.h"
#include "scene/car_model.h"

namespace nfsu {
namespace {

constexpr size_t kWindows = 6;
// In the order of BreakablePart from WindowFront on.
constexpr std::string_view kKeys[kWindows] = {"WINDOW_FRONT",     "WINDOW_REAR",        "WINDOW_LEFT_FRONT",
                                              "WINDOW_LEFT_REAR", "WINDOW_RIGHT_FRONT", "WINDOW_RIGHT_REAR"};
// Second group (entries 0x1ff..0x213 in 0x56a130): the names are not resolved, only the hashes are known.
constexpr uint32_t kSecondKeys[kWindows] = {0x90e09671, 0x13ee21f2, 0xd689a31b, 0xb8f3415c, 0x2433df4e, 0xf95d432f};

// Slot whose piece falls off with a part, none for all others.
std::optional<BreakablePart> part_of_slot(CarSlot slot) {
    if (slot == CarSlot::LeftMirror) return BreakablePart::MirrorLeft;
    if (slot == CarSlot::RightMirror) return BreakablePart::MirrorRight;
    if (slot == CarSlot::LicensePlate) return BreakablePart::PlateRear;
    return std::nullopt;
}

}  // namespace

std::optional<WindowPane> window_pane(uint32_t texture_key) {
    for (size_t i = 0; i < kWindows; ++i) {
        const bool second = kSecondKeys[i] == texture_key;
        if (!second && string_hash(kKeys[i]) != texture_key) continue;
        return WindowPane{static_cast<BreakablePart>(static_cast<size_t>(BreakablePart::WindowFront) + i), second};
    }
    return std::nullopt;
}

uint32_t WindowPane::texture(int stage) const {
    const std::string whole = second_group ? "WINDOW2" : "WINDOW";
    return string_hash(stage == 0 ? whole : whole + "_DAMAGE" + std::to_string(stage - 1));
}

void CarModel::set_damage(const DamageStages& damage) {
    if (damage == damage_) return;
    damage_ = damage;
    for (Piece& piece : pieces_) {
        for (const PaneLooks& pane : piece.info.panes) {
            const GlassLook& glass = pane.stages.at(static_cast<size_t>(damage.of(pane.window)));
            SurfaceLook& look = piece.info.looks.at(pane.group);
            look.texture = glass.texture;
            look.translucent = glass.translucent;
            look.alpha_test = glass.alpha_test;
        }
        const std::optional<BreakablePart> part = part_of_slot(piece.info.slot);
        piece.lost = part && damage.lost(*part);
    }
}

}  // namespace nfsu
