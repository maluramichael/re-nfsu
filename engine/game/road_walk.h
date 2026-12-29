#pragma once
// From node to node through the road network in race direction (Speed.exe 1.4: 0x5a53c0, 0x458bd0).
#include <functional>
#include <optional>

#include "assets/road_network.h"
#include "core/math.h"

namespace nfsu {

struct RoadPlace {
    const RoadSection* section = nullptr;
    int node = 0;
    bool over_branch = false;  // came here over a branch

    const RoadNode& at() const { return section->nodes[size_t(node)]; }
};

// What RoadLink::racer_kind tells a driver.
enum class BranchKind : uint8_t {
    Shortcut = 0,  // the skill decides
    Detour = 1,    // the same with a chance of its own, 0 in the file for every skill
    Follow = 2,
    DeadEnd = 3,  // the road ends for everybody
    Half = 4,     // one car out of two
    Never = 5,
    Closed = 7,        // to the roads outside the race
    FollowPlayer = 8,  // the player's driver follows it
};

// Does the driver take this branch? index: in RoadNetwork::links.
using TakeBranch = std::function<bool(size_t index, const RoadLink& link)>;

// Next node that is not where the car is already. nullopt: the road ends.
std::optional<RoadPlace> next_road_place(const RoadNetwork& roads, const RoadPlace& from, int side,
                                         const TakeBranch& take);

// The closest node of the race roads, with the height. line: only sections with this racing line, -1 all.
RoadPlace closest_road_place(const RoadNetwork& roads, Vec3 position, int side, int line);

}  // namespace nfsu
