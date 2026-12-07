#include "physics/drag_shift.h"

#include <algorithm>
#include <cmath>

namespace nfsu::drag {
namespace {

// Speed.exe 1.4, 0x6fff60: vier Leistungsklassen zu neun Floats, Index = Gang im Spielmaß (0 = R).
constexpr int kClasses = 4, kGears = 9;
constexpr float kWindow[kClasses][kGears] = {
    {0, 560, 360, 175, 160, 140, 140, 0, 0},
    {0, 600, 400, 230, 220, 160, 160, 0, 0},
    {0, 850, 550, 300, 250, 200, 180, 0, 0},
    {0, 1100, 750, 400, 325, 290, 230, 0, 0},
};

constexpr float kEarlyShare = 0.95f;     // 0x6fff58
constexpr float kLightLead = 1500.0f;    // 0x4a4a50: Anlauf des Schaltlichts in U/min
constexpr float kHeatRise = 0.35f;       // 0x6ffff8, je s ab der Redline
constexpr float kHeatFall = -0.1f;       // 0x700000, je s darunter
constexpr float kHeatLimit = 0.95f;      // 0x6cc968
constexpr float kBlowSeconds = 1.0f;     // 0x6b7208
constexpr float kHeatTorqueFrom = 0.7f;  // 0x6ffff0
constexpr float kHeatTorqueSpan = 0.3f;
constexpr float kHeatTorqueDiv = 1.1f;  // 0x6b720c

}  // namespace

float shift_window(int perf_class, int game_gear) {
    if (game_gear < 0 || game_gear >= kGears) return 0;
    return kWindow[std::clamp(perf_class, 0, kClasses - 1)][game_gear];
}

float shift_quality(float rpm, float shift_rpm, float window) {
    const float d = shift_rpm - rpm;
    if (d < 0) return -d < (1.0f - kEarlyShare) * window ? 1.0f : -1.0f;
    const float f = window > 0 ? std::max(0.0f, 1.0f - d / (kEarlyShare * window)) : 0.0f;
    return f <= 0 ? 0.0f : (f >= 0.5f ? 0.85f : 0.5f);
}

uint32_t shift_message(float q) {
    if (q < 0) return kOverRevLabel;
    if (q == 0) return kShortShiftLabel;
    return perfect_shift(q) ? kPerfectShiftLabel : kGoodShiftLabel;
}

ShiftLight shift_light(float rpm, float shift_rpm, float window) {
    const float green = shift_rpm - 0.5f * kEarlyShare * window;
    if (rpm < green - kLightLead) return ShiftLight::Base;
    if (rpm < green) return ShiftLight::Approach;
    return rpm <= shift_rpm + (1.0f - kEarlyShare) * window ? ShiftLight::Shift : ShiftLight::TooLate;
}

void update_heat(EngineHeat& h, float now, float rpm, float redline_rpm, bool hold) {
    if (h.blown) return;
    if (hold) h.clock = now;
    const float dt = now - h.clock;
    h.clock = now;
    const float rate = rpm >= redline_rpm ? kHeatRise : kHeatFall;
    if (rate < 0 || h.heat < 1.0f) h.heat += rate * dt;
    h.heat = std::max(h.heat, 0.0f);
    if (h.heat < kHeatLimit) {
        h.hot_since = 0;
        return;
    }
    if (h.hot_since == 0) h.hot_since = now;
    if (now - h.hot_since > kBlowSeconds) h.blown = true;
}

float heat_torque_scale(float heat) {
    if (!(heat > kHeatTorqueFrom)) return 1.0f;
    // Eigene Klemme bei 0: das Spiel rechnet bei h = 1.5 (Totalschaden) negativ weiter.
    return std::max(0.0f, (1.0f - (heat - kHeatTorqueFrom) / kHeatTorqueSpan) / kHeatTorqueDiv);
}

float boost_scale(float quality, float seconds) {
    const float b = (kBoostSeconds - seconds) / kBoostSeconds * quality * 2.0f;  // 0x6b7200
    return b > 0 ? 1.0f + b : 1.0f;
}

}  // namespace nfsu::drag
