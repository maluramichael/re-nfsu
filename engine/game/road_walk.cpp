#include "game/road_walk.h"

#include <cmath>
#include <limits>

namespace nfsu {
namespace {

constexpr float kSameNode = 0.1f;  // 0x6cc7b8, m: a branch to the place where the car is already
constexpr int kMostJumps = 40;     // guard against branches in a circle
constexpr int kSideStreet = 1;     // RoadSection::list
constexpr uint8_t kNoLink = 0xff;  // RoadNode::link

std::optional<RoadPlace> successor(const RoadNetwork& roads, const RoadPlace& from, int side, const TakeBranch& take) {
    for (const uint8_t index : from.at().link) {
        if (index == kNoLink) break;
        const RoadLink& link = roads.links[index];
        if (int(link.side) != side) continue;
        if (BranchKind(link.racer_kind) == BranchKind::DeadEnd) return std::nullopt;
        if (take(index, link)) return RoadPlace{roads.section(link.to_section), int(link.to_node), true};
    }
    const int next = from.node + (side == 0 ? 1 : -1);
    if (next < 0 || next >= int(from.section->nodes.size())) return std::nullopt;
    return RoadPlace{from.section, next, false};
}

}  // namespace

std::optional<RoadPlace> next_road_place(const RoadNetwork& roads, const RoadPlace& from, int side,
                                         const TakeBranch& take) {
    std::optional<RoadPlace> to = from;
    bool over_branch = false;
    for (int guard = 0; guard < kMostJumps; ++guard) {
        to = successor(roads, *to, side, take);
        if (!to) return to;
        over_branch = over_branch || to->over_branch;
        const Vec3 d = to->at().position - from.at().position;
        if (std::sqrt(d.x * d.x + d.y * d.y) < kSameNode) continue;
        to->over_branch = over_branch;
        return to;
    }
    return std::nullopt;
}

RoadPlace closest_road_place(const RoadNetwork& roads, Vec3 position, int side, int line) {
    RoadPlace best;
    float best_square = std::numeric_limits<float>::max();
    for (const RoadSection& s : roads.sections) {
        if (s.list == kSideStreet) continue;
        if (line >= 0 && !s.racing_line[size_t(side * kRacingLines + line)]) continue;
        for (size_t i = 0; i < s.nodes.size(); ++i) {
            const Vec3 d = s.nodes[i].position - position;
            const float square = dot(d, d);
            if (square < best_square) best_square = square, best = {&s, int(i), false};
        }
    }
    return best;
}

}  // namespace nfsu
