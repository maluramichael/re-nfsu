#pragma once
// One opponent on a straight road and the cars around it, for the tests of its actions (game/opponent_actions.h), and a
// straight road for a whole AiDriver.
#include <cmath>
#include <vector>

#include "assets/road_network.h"
#include "game/opponent_actions.h"
#include "game/route.h"

namespace nfsu::test {

inline constexpr float kStep = 1.0f / 60.0f;
inline constexpr float kEdge = 8.0f;  // m from the line to each edge of the road
inline constexpr double kLate = 60.0;

inline bool same(float a, float b) {
    return std::fabs(a - b) < 0.001f;
}

// Twenty nodes, 10 m apart, on a straight road.
inline std::vector<PathNode> straight_nodes() {
    std::vector<PathNode> out;
    for (int i = 1; i <= 20; ++i) out.push_back({10.0f * float(i), -kEdge, kEdge, 0, 0});
    return out;
}

inline Neighbour car_at(float gap, float speed, float lateral) {
    Neighbour n;
    n.id = 1;
    n.gap = gap;
    n.speed = speed;
    n.place = {lateral, -kEdge, kEdge, 0};
    return n;
}

// One opponent at 30 m/s on its line and the cars around it.
struct Scene {
    explicit Scene(int aggression = 1) : actions({aggression}) { own.speed = 30; }

    OpponentActions::Order step(float dt = kStep) {
        const OpponentActions::Order order = actions.update({seconds, dt, own, others, nodes});
        for (size_t i = 0; i < order.offsets.size(); ++i) nodes[i].offset = order.offsets[i];
        return order;
    }
    OpponentAction after_step() {
        step();
        return actions.action();
    }

    OpponentActions actions;
    OpponentBody own;
    std::vector<Neighbour> others;
    std::vector<PathNode> nodes = straight_nodes();
    double seconds = kLate;
};

// Open road along +x, 2000 m, as a route and as a road network with the racing line on the nodes.
inline TrackData long_route() {
    TrackData d;
    RoutePath p;
    p.closed = false;
    p.end_node = 21;
    p.spline_points = 21;
    p.length = 2000.0f;
    d.paths.push_back(p);
    for (int i = 0; i <= 20; ++i) {
        RouteNode n;
        n.x = 100.0f * float(i);
        n.distance = n.x;
        d.nodes.push_back(n);
    }
    return d;
}

inline RoadNetwork long_road() {
    RoadSection s;
    s.racing_line[0] = true;
    for (int i = 0; i <= 200; ++i) {
        RoadNode n;
        n.position = {10.0f * float(i), 0, 0};
        n.forward = {1, 0, 0};
        n.backward = {-1, 0, 0};
        n.width_left = n.width_right = kEdge;
        n.route_distance = n.position.x;
        s.nodes.push_back(n);
    }
    RoadNetwork net;
    net.sections = {s};
    net.section_index[0] = 0;
    return net;
}

}  // namespace nfsu::test
