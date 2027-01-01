#pragma once
// How fast an opponent wants to drive, as in Speed.exe 1.4 (0x44c550). The original works out neither a curvature nor
// a braking distance: every node of the road network holds a speed for each racing line, and the slowing down before a
// corner is already in these speeds. docs/module-dynamics/opponents.md, "Corner and brake limits of the opponents".
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/road_network.h"
#include "game/error_window.h"
#include "game/route.h"
#include "game/rubber_band.h"

namespace nfsu {

// The speeds of one racing line in one direction, by node. Keeps no reference to the road network.
class RoadPace {
public:
    // Speed where the file has none (0x6ccac0).
    static constexpr float kDefaultSpeed = 30.0f;

    // line: performance class of the car (0x44baf0), 0 fastest.
    RoadPace(const RoadNetwork& roads, const Route& route, int line);

    // Speed in m/s at the node closest to the car, or shift nodes beside it in node order. The section ends hold the
    // shift. distance: of the car along the route, so that a road above or below does not count.
    [[nodiscard]] float speed(Vec3 car, float distance, int shift = 0) const;

private:
    struct Node {
        Vec3 position;
        float distance = 0;  // along the route in race direction
        float speed = 0;
        size_t first = 0;  // of its section in nodes_
        size_t last = 0;
    };
    const Route& route_;
    std::vector<Node> nodes_;
};

struct PedalInput {
    float target = 0;  // m/s
    float speed = 0;
    float slip = 0;            // of all tyres (slip_for_pedals)
    bool cut_by_slip = false;  // the race is 10 s old
};

// Slip of the tyres as the driver counts it (0x45e7b0): the sum of the wheels with more than 4 m/s.
float slip_for_pedals(const std::array<float, 4>& wheel_slip, float forward_speed);

// Throttle and brake for a wanted speed: the controller of the original's drivers (0x45fc90). Its output is added to
// the pedal of the frame before, throttle above 0 and brake below.
class PedalControl {
public:
    // One frame, returns the pedal -1..1.
    float update(const PedalInput& in, float dt);
    void release() { *this = {}; }

private:
    static constexpr size_t kWindow = 4;  // frames (0x70051c, 0x700520)
    float correction() const;
    float slip_limit() const;

    ErrorWindow<kWindow> error_, slip_;
    float pedal_ = 0;
};

// What one opponent makes of the speeds of the road.
class OpponentPace {
public:
    OpponentPace(const RoadPace& road, const RacerAiTuning& tuning, int skill, uint32_t seed);

    // Raw value of the rubber band (ctx+0x4b8), also below 1.
    void set_scale(float scale) { scale_ = scale; }
    [[nodiscard]] float target_speed(Vec3 car, float distance, float dt);
    PedalControl& pedals() { return pedals_; }

private:
    const RoadPace& road_;
    PedalControl pedals_;
    float factor_;    // of the skill
    int reach_;       // nodes the driver may look ahead or behind
    float interval_;  // s until it looks at another node
    float since_ = 0;
    float scale_ = 1.0f;
    int shift_ = 0;
    uint32_t random_;
};

}  // namespace nfsu
