#pragma once
// The way of a drag opponent through the next 200 m, around walls, traffic and the other racers.
// Speed.exe 1.4 searches a route over the lanes of the road network too (0x45cff0, called from
// AIActionAvoidCrossTraffic). Own rebuild: the road is a grid of places along and across the race route, and a short
// search finds the cheapest way over it. Obstacles that stand in a row at different sides (tracks 1207 and 1214) need
// two lane changes one after the other, which a choice of one lane does not see.
#include <vector>

#include "core/math.h"
#include "game/drag_lanes.h"
#include "game/road_obstacle.h"
#include "game/route.h"
#include "physics/track_collision.h"

namespace nfsu {

// A racer as this search sees him: where he is and which lane he drives to.
struct LaneUser {
    float distance = 0, lateral = 0;  // on the route
    float slope = 0;                  // metres across per metre along, now
    float speed = 0;
    float braking = 0;  // m/s², 0 = keeps its speed
    float lane = 0;
    float half_length = 2.3f;
    float height = 0;

    float arrival(float meters) const;  // s until it has driven so far
};

struct DragWay {
    float lane = 0;      // where to steer to, across the route
    float free = 0;      // metres to the first place where this way hits a wall or traffic, at most the sight
    float train = 0;     // metres to the first place where this way meets the train, at most the sight
    bool brake = false;  // there is no way through at full speed
    bool stop = false;   // the train is so near that the car has to stop now (DragRace::best_way)
};

class DragPath {
public:
    // from: a place on the road at the start, everything ahead of it gets a grid.
    DragPath(const Route& route, const TrackCollision& walls, const DragLanes& lanes, Vec3 from);

    // Boxes of street props: the way goes around them where it can. route: the one of the constructor.
    void add_props(const Route& route, const std::vector<Box3>& boxes);

    // look: metres ahead at which the lane of the way is taken. traffic may be nullptr.
    DragWay plan(const LaneUser& me, float look, const std::vector<LaneUser>& rivals,
                 const std::vector<ObstacleForecast>* traffic) const;

private:
    struct Cell {
        float cost = 0;    // of driving over this place
        float height = 0;  // z of the road
        bool hit = false;
        bool train = false;  // hit by the train
    };
    using Field = std::vector<Cell>;  // rows along, kCells places across each

    using Heights = std::vector<float>;  // of the road, one per place of a row

    void add_walls(size_t row, const RouteSample& middle, const TrackCollision& walls, Heights& height);
    void add_lanes(size_t row, const std::vector<float>& lanes);
    void add_wall_margin();
    void add_prop(const Route& route, const Box3& box);
    Field field_ahead(const LaneUser& me, size_t rows) const;
    static void add_traffic(Field& field, const LaneUser& me, const std::vector<ObstacleForecast>& traffic);
    static void add_train_lanes(Field& field);
    static void add_obstacle(Cell* row, float along, const RoadObstacle& o, bool train);
    static void add_rivals(Field& field, const LaneUser& me, const std::vector<LaneUser>& rivals);

    // Places the cheapest way passes, in metres across, one per move of the search.
    static std::vector<float> cheapest_way(const Field& field, const LaneUser& me, size_t moves);

    float start_ = 0;  // distance of row 0 on the route
    Field field_;      // walls and distance to the lanes
};

}  // namespace nfsu
