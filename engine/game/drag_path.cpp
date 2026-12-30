#include "game/drag_path.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace nfsu {
namespace {

// The grid. All values are own ones.
constexpr float kRow = 2.0f;        // m between two rows: the sphere of the car (radius 1 m) leaves no gap
constexpr float kCell = 0.5f;       // m between two places of a row
constexpr float kSide = 16.0f;      // m to both sides of the route, as DragLanes
constexpr int kCells = 65;          // 2 * kSide / kCell + 1
constexpr float kBehind = 10.0f;    // m of grid behind the start
constexpr float kCarRadius = 1.0f;  // sphere of the wall contact (resolve_track_contacts)
constexpr float kSphereHeight = 0.6f;
constexpr float kStepUp = 1.0f;  // m the road may rise from one row to the next

// The search: one move every kMoveRows rows, sideways by up to kMaxSlope places. How far a move may differ from the one
// before follows from the grip.
constexpr int kMoveRows = 6;
constexpr float kMove = kRow * float(kMoveRows);  // m
constexpr int kMaxSlope = 4;
constexpr int kSlopes = 2 * kMaxSlope + 1;
constexpr float kAcross = 10.0f;  // m/s² across the road that the cars hold
constexpr float kSightMin = 80.0f, kSightSeconds = 3.5f;

// Costs. Hitting something outweighs every detour.
constexpr float kHitCost = 1000.0f;
constexpr float kNearCost = 6.0f;         // beside a wall
constexpr float kTrafficNearCost = 2.0f;  // beside a traffic car
constexpr float kRivalCost = 8.0f;        // for each row side by side: bodywork contact, no crash
constexpr float kPropCost = 20.0f;        // for each row through a street prop: no crash, but it costs speed
constexpr float kLaneCost = 1.0f;         // per m beside the next lane, so the cars keep to the lanes
constexpr float kSlopeCost = 0.6f;        // per place sideways
constexpr float kTurnCost = 1.0f;         // for each change of the slope
constexpr float kUnreached = 1e9f;

constexpr float kTrafficGap = 1.5f, kTrafficMargin = 0.4f;  // m kept free along and across
constexpr float kDoubt = 2.0f;                              // m around it that count as near: the forecast may be off
constexpr float kTouching = 10.0f;      // m: a rival touched nearer than this is no reason to brake any more
constexpr float kTrainLaneCost = 2.0f;  // for each row in a lane that the train closes further on
constexpr float kStartAgain = 15.0f;    // m/s
constexpr float kRivalGap = 0.5f, kRivalMargin = 0.2f;
constexpr float kOtherLevel = 5.0f;  // m of height: another road above or below

float lateral_of(int cell) {
    return float(cell) * kCell - kSide;
}
int cell_of(float lateral) {
    return std::clamp(int(std::floor((lateral + kSide) / kCell + 0.5f)), 0, kCells - 1);
}
size_t at(size_t row, int cell) {
    return row * size_t(kCells) + size_t(cell);
}

// State of the search after a move: place and slope of the move that led there.
struct Step {
    float cost = kUnreached;
    int from = -1;  // index of the state before
};
constexpr int kStates = kCells * kSlopes;
using Layer = std::array<Step, size_t(kStates)>;

// Places by which a move may differ from the one before at this speed.
int most_turn(float speed) {
    const float t = kMove / (std::max)(speed, 1.0f);
    return std::clamp(int(kAcross * t * t / kCell), 1, kMaxSlope);
}

int state_of(int cell, int slope) {
    return cell * kSlopes + slope + kMaxSlope;
}

}  // namespace

float LaneUser::arrival(float meters) const {
    if (braking <= 0) return meters / (std::max)(speed, 1.0f);
    const float rest = speed * speed - 2.0f * braking * meters;
    constexpr float kNever = 60.0f;  // s, it stops before
    return rest <= 0 ? kNever : (speed - std::sqrt(rest)) / braking;
}

DragPath::DragPath(const Route& route, const TrackCollision& walls, const DragLanes& lanes, Vec3 from)
    : start_(route.project(from).distance - kBehind) {
    const size_t rows = size_t((std::max)(0.0f, route.length() - start_) / kRow);
    field_.assign(rows * size_t(kCells), {});
    Heights height(size_t(kCells), from.z);
    for (size_t row = 0; row < rows; ++row) {
        const float distance = start_ + float(row) * kRow;
        add_walls(row, route.at(distance), walls, height);
        add_lanes(row, lanes.at(distance));
    }
    add_wall_margin();
}

void DragPath::add_props(const Route& route, const std::vector<Box3>& boxes) {
    for (const Box3& box : boxes) add_prop(route, box);
}

// height: of the row before, each column on its own. On 1214 the outer lanes climb a ramp beside the middle of the
// road.
void DragPath::add_walls(size_t row, const RouteSample& middle, const TrackCollision& walls, Heights& height) {
    const Vec3 across = lateral_axis(middle.tangent);
    const Heights before = height;
    std::vector<SphereContact> contacts;
    for (int cell = 0; cell < kCells; ++cell) {
        const Vec3 p = middle.point + across * lateral_of(cell);
        // From the column itself and from both beside it: a column that fell into a gap finds the road again.
        const int left = (std::max)(cell - 1, 0), right = (std::min)(cell + 1, kCells - 1);
        const float reach = (std::max)({before[size_t(left)], before[size_t(cell)], before[size_t(right)]});
        float& z = height[size_t(cell)];
        SurfaceHit ground;
        const bool road = walls.surface_at(p.x, p.y, reach + kStepUp, ground);
        if (road) z = ground.height;
        const Vec3 sphere{p.x, p.y, z + kSphereHeight};
        field_[at(row, cell)].height = z;
        field_[at(row, cell)].hit =
            !road || walls.sphere_contacts(sphere, kCarRadius, polygon_kind::Wall, contacts) != 0;
    }
}

void DragPath::add_lanes(size_t row, const std::vector<float>& lanes) {
    for (int cell = 0; cell < kCells; ++cell) {
        float beside = lanes.empty() ? 0.0f : kSide;
        for (const float lane : lanes) beside = (std::min)(beside, std::fabs(lane - lateral_of(cell)));
        Cell& c = field_[at(row, cell)];
        c.cost = c.hit ? kHitCost : beside * kLaneCost;
    }
}

void DragPath::add_wall_margin() {
    const Field plain = field_;
    for (size_t row = 0; row * size_t(kCells) < field_.size(); ++row)
        for (int cell = 0; cell < kCells; ++cell) {
            const bool near =
                (cell > 0 && plain[at(row, cell - 1)].hit) || (cell + 1 < kCells && plain[at(row, cell + 1)].hit);
            if (near && !plain[at(row, cell)].hit) field_[at(row, cell)].cost += kNearCost;
        }
}

// A prop that was knocked away stays in the grid: it may lie there.
void DragPath::add_prop(const Route& route, const Box3& box) {
    const Vec3 middle = (box.lo + box.hi) * 0.5f, half = (box.hi - box.lo) * 0.5f;
    const RouteSample s = route.project(middle);
    if (s.off_route > kSide) return;
    const Vec3 across = lateral_axis(s.tangent);
    const float deep = std::fabs(s.tangent.x) * half.x + std::fabs(s.tangent.y) * half.y + kCarRadius;
    const float wide = std::fabs(across.x) * half.x + std::fabs(across.y) * half.y + kCarRadius;
    const auto rows = static_cast<ptrdiff_t>(field_.size() / size_t(kCells));
    const auto first = static_cast<ptrdiff_t>(std::ceil((s.distance - deep - start_) / kRow));
    const auto last = static_cast<ptrdiff_t>(std::floor((s.distance + deep - start_) / kRow));
    for (ptrdiff_t row = (std::max<ptrdiff_t>)(first, 0); row <= last && row < rows; ++row)
        for (int cell = 0; cell < kCells; ++cell) {
            Cell& c = field_[at(size_t(row), cell)];
            const bool here = std::fabs(c.height - box.lo.z) < kOtherLevel;  // not on a bridge above
            if (!c.hit && here && std::fabs(lateral_of(cell) - s.lateral) < wide) c.cost += kPropCost;
        }
}

DragPath::Field DragPath::field_ahead(const LaneUser& me, size_t rows) const {
    Field out(rows * size_t(kCells));
    const auto first = static_cast<ptrdiff_t>((me.distance - start_) / kRow);
    const auto have = static_cast<ptrdiff_t>(field_.size() / size_t(kCells));
    for (size_t row = 0; row < rows; ++row) {
        const ptrdiff_t from = first + static_cast<ptrdiff_t>(row);
        if (from < 0 || from >= have) continue;  // no grid there: free road
        std::copy_n(field_.begin() + from * kCells, kCells, out.begin() + static_cast<ptrdiff_t>(at(row, 0)));
    }
    return out;
}

void DragPath::add_traffic(Field& field, const LaneUser& me, const std::vector<ObstacleForecast>& traffic) {
    const size_t rows = field.size() / size_t(kCells);
    for (const ObstacleForecast& forecast : traffic) {
        if (std::fabs(forecast.at[0].height - me.height) > kOtherLevel) continue;
        for (size_t row = 0; row < rows; ++row) {
            const float ahead = float(row) * kRow;
            // Who waits before the train starts again as soon as it is gone.
            const float t = forecast.train ? ahead / (std::max)(me.speed, kStartAgain) : me.arrival(ahead);
            const RoadObstacle o = forecast.after(t);
            const float along =
                std::fabs(o.distance - me.distance - ahead) - (me.half_length + o.half_length + kTrafficGap);
            if (along <= kDoubt) add_obstacle(&field[at(row, 0)], along, o, forecast.train);
        }
    }
}

// A lane the train will close is worse from here on: a car that leaves it early has something in hand.
void DragPath::add_train_lanes(Field& field) {
    for (int cell = 0; cell < kCells; ++cell) {
        bool closed = false;
        for (size_t row = field.size() / size_t(kCells); row-- > 0;) {
            Cell& c = field[at(row, cell)];
            closed = closed || c.train;
            if (closed) c.cost += kTrainLaneCost;
        }
    }
}

// row: its first cell. along: m of road between the car in this row and the obstacle, negative side by side.
void DragPath::add_obstacle(Cell* row, float along, const RoadObstacle& o, bool train) {
    const float reach = o.half_width + kCarRadius + kTrafficMargin;
    for (int cell = 0; cell < kCells; ++cell) {
        const float gap = std::fabs(lateral_of(cell) - o.lateral) - reach;
        Cell& c = row[cell];
        if (gap < 0 && along < 0)
            c.hit = true, c.train = c.train || train, c.cost += kHitCost;
        else if (gap < kDoubt)
            c.cost += kTrafficNearCost;
    }
}

void DragPath::add_rivals(Field& field, const LaneUser& me, const std::vector<LaneUser>& rivals) {
    const size_t rows = field.size() / size_t(kCells);
    for (const LaneUser& r : rivals) {
        // He who drives beside me cannot come over, however much he steers: I hold my lane.
        const bool beside = std::fabs(r.distance - me.distance) < me.half_length + r.half_length;
        const float target = beside ? r.lateral : r.lane;
        for (size_t row = 0; row < rows; ++row) {
            const float ahead = float(row) * kRow, t = me.arrival(ahead);
            if (std::fabs(r.distance + r.speed * t - me.distance - ahead) > me.half_length + r.half_length + kRivalGap)
                continue;
            const float lateral = r.lateral + (target - r.lateral) * (std::min)(1.0f, t);  // there in about a second
            for (int cell = 0; cell < kCells; ++cell)
                if (std::fabs(lateral_of(cell) - lateral) < 2 * kCarRadius + kRivalMargin) {
                    Cell& c = field[at(row, cell)];
                    c.cost += kRivalCost;
                    c.hit = c.hit || ahead > kTouching;
                }
        }
    }
}

std::vector<float> DragPath::cheapest_way(const Field& field, const LaneUser& me, size_t moves) {
    std::vector<Layer> layers(moves + 1);
    const int turn = most_turn(me.speed);
    const int slope = std::clamp(int(std::lround(me.slope * kMove / kCell)), -kMaxSlope, kMaxSlope);
    layers[0][size_t(state_of(cell_of(me.lateral), slope))].cost = 0;
    // Cost of the places a move passes that starts in row first at cell and goes s places sideways.
    const auto cost_of_move = [&field](size_t first, int cell, int s) {
        float cost = kSlopeCost * float(std::abs(s));
        for (int k = 1; k <= kMoveRows; ++k) {
            const float lateral = lateral_of(cell) + float(s * k) * kCell / float(kMoveRows);
            cost += field[at(first + size_t(k), cell_of(lateral))].cost;
        }
        return cost;
    };
    for (size_t m = 0; m < moves; ++m)
        for (int from = 0; from < kStates; ++from) {
            const float before = layers[m][size_t(from)].cost;
            if (before >= kUnreached) continue;
            const int cell = from / kSlopes, was = from % kSlopes - kMaxSlope;
            for (int s = (std::max)(was - turn, -kMaxSlope); s <= (std::min)(was + turn, kMaxSlope); ++s) {
                const int next = std::clamp(cell + s, 0, kCells - 1);  // the edge of the grid holds a car on it
                const float cost =
                    before + kTurnCost * float(std::abs(s - was)) + cost_of_move(m * size_t(kMoveRows), cell, s);
                Step& to = layers[m + 1][size_t(state_of(next, s))];
                if (cost < to.cost) to = {cost, from};
            }
        }

    // Back from the cheapest end.
    const auto cheaper = [](const Step& a, const Step& b) { return a.cost < b.cost; };
    int state = int(std::min_element(layers[moves].begin(), layers[moves].end(), cheaper) - layers[moves].begin());
    std::vector<float> laterals(moves + 1);
    for (size_t m = moves + 1; m-- > 0;) {
        laterals[m] = lateral_of(state / kSlopes);
        state = layers[m][size_t(state)].from;
    }
    return laterals;
}

DragWay DragPath::plan(const LaneUser& me, float look, const std::vector<LaneUser>& rivals,
                       const std::vector<ObstacleForecast>* traffic) const {
    const float sight = (std::max)(kSightMin, me.speed * kSightSeconds);
    const size_t moves = size_t(sight / kMove);
    Field field = field_ahead(me, moves * size_t(kMoveRows) + 1);
    if (traffic) add_traffic(field, me, *traffic);
    add_train_lanes(field);
    add_rivals(field, me, rivals);

    const std::vector<float> laterals = cheapest_way(field, me, moves);
    const auto lateral_at = [&laterals, moves](float ahead) {
        const float slot = std::clamp(ahead / kMove, 0.0f, float(moves));
        const size_t k = (std::min)(size_t(slot), moves - 1);
        return laterals[k] + (laterals[k + 1] - laterals[k]) * (slot - float(k));
    };
    DragWay way;
    way.lane = lateral_at(look);
    way.free = way.train = sight;
    for (size_t row = moves * size_t(kMoveRows); row-- > 1;) {
        const Cell& c = field[at(row, cell_of(lateral_at(float(row) * kRow)))];
        if (c.hit) way.free = float(row - 1) * kRow;
        if (c.train) way.train = float(row - 1) * kRow;
    }
    return way;
}

}  // namespace nfsu
