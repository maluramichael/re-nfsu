#pragma once
// The way of an opponent over the road network: points on the racing line of its performance class, as in Speed.exe 1.4
// (0x44cf30, 0x45ae10, 0x45c370). docs/module-dynamics/opponents.md, "Racing lines of the opponents".
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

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

// A node of the path as the actions of the driver see it. left and right: the edges of the road, m from the line.
struct PathNode {
    float distance = 0;  // m from the car
    float left = 0;
    float right = 0;
    float line = 0;    // the line itself, m to the right of the node
    float offset = 0;  // of the way the car follows now

    // 0x45c640: so much room to the edge, but the line itself is always allowed.
    [[nodiscard]] float keep_on_road(float wish, float room) const;
};

// Where a car is on the road beside the racing line, m to the right of the line.
struct RoadBeside {
    float lateral = 0;
    float left = 0;  // edges of the road
    float right = 0;
    float line = 0;  // m the line is to the right of the node

    // m beyond the edge, negative on the road.
    [[nodiscard]] float outside() const { return lateral > 0 ? lateral - right : left - lateral; }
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
    // The racing line at the next node, without the way of an action.
    [[nodiscard]] Vec3 line_ahead() const;
    // Direction of the road beside the car.
    [[nodiscard]] Vec3 road_direction() const;
    // Lateral position on the route (RouteSample::lateral) where the path passes this distance.
    [[nodiscard]] float lateral_at(float route_distance) const;

    // The points in front of the car, and the wish of an action for how far beside the line each of them lies.
    [[nodiscard]] std::vector<PathNode> nodes(Vec3 car) const;
    void set_offsets(const std::vector<float>& offsets);
    // Measured from the line of the path, like the offsets: after a branch it still runs into the new one.
    [[nodiscard]] RoadBeside beside_line(Vec3 position) const;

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
    [[nodiscard]] PathNode edges(const RoadPlace& place, float line) const;
    [[nodiscard]] float clamp_to_road(const Step& step, float offset, float margin) const;
    [[nodiscard]] bool left_road(Vec3 position) const;
    [[nodiscard]] bool on_section(const RoadSection* section) const;
    void restart(const Motion& car);
    [[nodiscard]] bool leads_on(const Step& next, Vec3 car) const;
    void extend(const Motion& car);
    void place_point(Step& step) const;
    [[nodiscard]] const Step* step_beside(Vec3 position) const;

    const RoadNetwork& roads_;
    const Route& route_;
    int side_;
    OpponentCar car_;
    BranchChooser branches_;
    std::optional<Step> passed_;  // the last one behind the car
    std::deque<Step> steps_;      // in front of it
    std::deque<Step> trail_;      // before passed_, for the cars that follow
    double race_seconds_ = 0;
};

}  // namespace nfsu
