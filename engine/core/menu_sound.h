#pragma once
// The sounds of the menus: asked for by the menus (frontend, UiSound), played by audio (menu_sample in
// audio/race_sounds.h). Which screen asks for which one: frontend/screen_sounds.h.
#include <cstddef>
#include <cstdint>

namespace nfsu {

enum class MenuSound : uint8_t {
    // Bank FE_COMMON, on most screens
    Up,
    Down,
    Left,
    Right,
    Select,
    Back,
    Dialog,
    Refused,
    // Bank FE_MB
    GarageLeft,
    GarageRight,
    CareerCarLeft,
    CareerCarRight,
    Choose,  // the first career car, "customize" in the car list, the colours of a vinyl
    TraxSelect,
    PaintGroup,
    // the visual parts, in the order of the page
    Body,
    Rims,
    Accessories,
    Paint,
    Decals,
    Vinyls,
    // the performance parts, in the order of UpgradeSpec::level
    Weight,
    Chassis,
    Engine,
    Turbo,
    Nitrous,
    Ecu,
    Transmission,
    Tyres,
    Brakes,
};
constexpr size_t kMenuSounds = static_cast<size_t>(MenuSound::Brakes) + 1;
constexpr int kPerformanceSounds = 9;  // from Weight on

}  // namespace nfsu
