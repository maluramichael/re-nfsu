#pragma once
// Right of way of the traffic at junctions, and braking before crests. Written after Speed.exe 1.4
// (docs/module-traffic.md, "Junctions" and "Crests"): entries 0x583c80 / 0x5aadf0, stop line 0x5a6e10 / 0x5aab20, right
// of way 0x5aaca0, release 0x5aaf10, two crossing cars 0x5aad10, crests 0x583910 / 0x5a6bc0.
#include <optional>
#include <vector>

#include "assets/road_network.h"
#include "game/lane_path.h"

namespace nfsu {

// The next junction on the way of a car.
struct JunctionApproach {
    int junction = 0;    // index into RoadNetwork::junctions
    int road = 0;        // which of its two roads the car drives on, 0 has the right of way
    float distance = 0;  // m from the front bumper to the stop line, negative behind it
};

class TrafficJunctions {
public:
    // network has to outlive the object.
    explicit TrafficJunctions(const RoadNetwork& network);

    // The first junction on the way, from the node closest to the car on. none: no junction in sight.
    [[nodiscard]] std::optional<JunctionApproach> approach(const LanePath& path, float speed, float half_length) const;
    // Car i reports to a junction, or leaves the one it reported to.
    void enter(size_t car, const JunctionApproach& approach, float speed);
    void leave(size_t car);
    // May a car that reported there drive on? If so, its road holds the junction from now on.
    [[nodiscard]] bool may_pass(const JunctionApproach& approach);
    // Each step: a junction is free again when no car of the road that holds it is near.
    void release();
    // Two cars on different roads of a junction, both before their stop lines: they are no obstacles to each other.
    [[nodiscard]] bool crossing(size_t a, size_t b) const;

private:
    struct Entry {
        int junction = 0;
        int road = 0;
        float distance = 0;
        float arrival = 0;  // s until the stop line
        float speed = 0;
    };
    float road_edge(const RoadJunction& junction, int road, int side) const;
    float first_arrival(int junction, int road) const;
    bool everybody_stands(int junction, int road) const;

    const RoadNetwork& network_;
    std::vector<std::optional<int>> holder_;     // per junction: the road that holds it, none = free
    std::vector<std::optional<Entry>> entries_;  // per car, none = no junction in sight
};

// Speed with which a car that wants to drive at cruise goes towards the sharpest crest ahead.
[[nodiscard]] float crest_speed(const LanePath& path, float speed, float cruise);

}  // namespace nfsu
