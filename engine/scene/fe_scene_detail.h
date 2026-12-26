#pragma once
// Shared frontend-scene render helpers and constants used by both backends.
#include <vector>

#include "fx/lamp_flares.h"
#include "scene/fe_scene.h"

namespace nfsu::fe_detail {

constexpr float kDeg = 3.14159265f / 180.0f;
constexpr float kSegment = 100.0f;  // Länge eines Segments in m (gemessen an TRFE_ROAD02_A .. 09_A)
constexpr float kLoop = 200.0f;     // Schleifenlänge (0x4ae530)
constexpr float kRoadZ = 0.291f;    // z-Versatz der Straße (0x4ae650)
constexpr int kMainSides = 2;       // segments each side of the car in the main view (0x6fb048)
constexpr int kSideSides = 1;       // in reflection and environment map (0x6fb04c, 0x6fb050)
constexpr int kLampFlare = 9;       // flare type of the ceiling lamps

// Flares of the lights as seen by one camera (mode 0 main, 1 environment map, 2 mirror image).
void add_flares(const FeView& view, int mode, const std::vector<fx::FlareLight>& lights,
                std::vector<fx::FlareQuad>& out);

}  // namespace nfsu::fe_detail
