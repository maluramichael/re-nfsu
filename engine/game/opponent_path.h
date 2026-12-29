#pragma once
// The way of an opponent over the road network: points on the racing line of its performance class, as in Speed.exe 1.4
// (0x44cf30, 0x45ae10, 0x45c370). docs/module-dynamics.md, "Racing lines of the opponents".
#include <array>
#include <cstdint>
#include <deque>
#include <optional>

#include "assets/road_network.h"
#include "core/math.h"
#include "game/road_walk.h"
#include "game/route.h"
#include "game/rubber_band.h"

namespace nfsu {

// Which branches an opponent takes (0x462840).
class BranchChooser {
public:
    // shortcuts: chance of the skill to take a branch of kind Shortcut.
    BranchChooser(float shortcuts, uint32_t seed) : shortcuts_(shortcuts), random_(seed) {}

    // race_seconds: since the start.
    bool take(size_t index, const RoadLink& link, double race_seconds);

private:
    [[nodiscard]] bool decide(BranchKind kind, double race_seconds);

    struct Decision {
        size_t link = 0;
        bool take = false;
    };
    float shortcuts_;
    uint32_t random_;
    // Every branch is decided once and remembered until eight others came (0x458bd0).
    std::array<std::optional<Decision>, 8> known_{};
    size_t oldest_ = 0;
};

struct OpponentCar {
    int line = 0;  // racing line, the performance class (0x44baf0)
    float half_width = 1.0f;
};

class OpponentPath {
public:
    // roads and route have to outlive the path.
    OpponentPath(const RoadNetwork& roads, const Route& route, OpponentCar car, const BranchChooser& branches);

    struct Motion {
        Vec3 position;
        Vec3 velocity;
        double race_seconds = 0;
    };
    // One frame: drops the points behind the car and adds new ones.
    void update(const Motion& car);
    void clear();

    // False without road: at a dead end or beside every racing line.
    [[nodiscard]] bool valid() const { return steps_.size() >= 2; }
    // The place so many metres along the path from the car (0x4590a0).
    [[nodiscard]] Vec3 ahead(Vec3 car, float distance) const;
    // Lateral position on the route (RouteSample::lateral) where the path passes this distance.
    [[nodiscard]] float lateral_at(float route_distance) const;

private:
    struct Step {
        RoadPlace place;
        float carry = 0;   // rest of the old line after a branch, m to the right of the new one
        float offset = 0;  // of the car's own way from the line, m to the right
        Vec3 point;
        RouteSample route;  // of point
    };
    [[nodiscard]] float line_offset(const RoadPlace& place) const;
    [[nodiscard]] float edge_margin(float speed) const;
    [[nodiscard]] float clamp_to_road(const Step& step, float offset, float margin) const;
    [[nodiscard]] bool left_road(Vec3 position) const;
    [[nodiscard]] bool on_section(const RoadSection* section) const;
    void restart(const Motion& car);
    void extend(const Motion& car);
    void place_point(Step& step) const;

    const RoadNetwork& roads_;
    const Route& route_;
    int side_;
    OpponentCar car_;
    BranchChooser branches_;
    std::optional<Step> passed_;  // the last one behind the car
    std::deque<Step> steps_;      // in front of it
    double race_seconds_ = 0;
};

}  // namespace nfsu
