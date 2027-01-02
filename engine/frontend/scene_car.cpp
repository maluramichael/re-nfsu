#include "frontend/scene_car.h"

#include <tuple>

#include "frontend/front_end_flow.h"
#include "game/career.h"

namespace nfsu::frontend {
namespace {

// FE_SKYLINE has parts only, its performance levels are stock (0x417600 clears them before the preset goes on). The
// original also names DUMMY_SKIN1 and DUMMY_WHEEL1 for this car. Those are no parts but the textures (RideInfo +0x444,
// +0x448) into which it mixes the paint and the rim colour; assemble_car makes textures of its own for both.
SceneCar showroom_car(const FrontEndFlow& flow) {
    const std::optional<CarPreset>& preset = flow.showroom_preset();
    if (!preset) return {"SKYLINE", {}};  // a copy without the preset
    return {preset->car, preset->parts};
}

}  // namespace

bool operator==(const SceneCar& a, const SceneCar& b) {
    return std::tie(a.name, a.parts, a.brake_level, a.engine_level) ==
           std::tie(b.name, b.parts, b.brake_level, b.engine_level);
}

bool operator!=(const SceneCar& a, const SceneCar& b) {
    return !(a == b);
}

SceneCar scene_car(const FrontEndFlow& flow, const SceneCar& last) {
    if (flow.screen() == Screen::Profile) return showroom_car(flow);  // on every visit (0x417700)
    const std::string shown = flow.shown_car();
    if (!shown.empty())
        return {shown, flow.shown_parts(), flow.shown_brake_level(), flow.shown_upgrades().level[size_t(kEnginePath)]};
    if (!last.name.empty()) return last;
    return showroom_car(flow);  // first main menu of the program (0x4b2c30, [0x78eb10] is set once and never cleared)
}

}  // namespace nfsu::frontend
