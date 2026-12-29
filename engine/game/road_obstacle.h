#pragma once
// Ein Hindernis auf der Rennroute, wie es die eigenen Gegner (game/ai_driver, game/drag_race) sehen. Eigene
// Schnittstelle: Die Gegner des Originals fahren auf dem Straßennetz und bekommen ihre Nachbarn von dort.

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "core/math.h"
#include "game/route.h"

namespace nfsu {

struct RoadObstacle {
    float distance = 0;       // Strecke auf der Route in Rennrichtung
    float lateral = 0;        // quer zur Route entlang lateral_axis
    float speed = 0;          // Tempo entlang der Route, negativ = Gegenverkehr
    float lateral_speed = 0;  // Tempo quer zur Route (Querverkehr, Spurwechsel)
    float half_length = 2.3f;
    float half_width = 1.0f;
    float height = 0;  // z, gegen Brücken und Unterführungen
    Vec3 position;
    std::size_t id = 0;  // of the traffic car, the same in every step
    // Far edge of the side street it came from, m along the route. Traffic that drives along the race road has none.
    std::optional<float> side_street_end;
};

struct MovingBox {
    Vec3 position, forward, velocity, size;  // size: length, width, height
};

// The box as seen from the place s of the route it stands at.
[[nodiscard]] RoadObstacle on_route(const RouteSample& s, const MovingBox& box);

// The same obstacle now and in the next seconds, on its lane (Traffic::forecast). The road shifts sideways against the
// race route, so distance and lateral must not simply be carried on with the speed of now.
struct ObstacleForecast {
    static constexpr float kEvery = 0.5f;  // s between two entries
    static constexpr int kCount = 9;
    std::array<RoadObstacle, kCount> at;
    bool train = false;  // no room beside it: who meets it has to stop before it

    // Place and size t seconds from now, between two entries by their share. After the last entry it stays there.
    RoadObstacle after(float t) const {
        const float slot = (std::min)(t / kEvery, float(kCount - 1));
        const auto from = static_cast<std::size_t>(slot);
        const RoadObstacle& a = at[from];
        const RoadObstacle& b = at[(std::min)(from + 1, at.size() - 1)];
        const float share = slot - float(from);
        RoadObstacle o = a;
        o.distance += (b.distance - a.distance) * share;
        o.lateral += (b.lateral - a.lateral) * share;
        o.half_length += (b.half_length - a.half_length) * share;
        o.half_width += (b.half_width - a.half_width) * share;
        return o;
    }
};

// A racer as the others see it on the race route (AiDriver::set_rivals).
struct RoadRacer {
    float distance = 0;  // along the route in race direction
    float along = 0;     // speed along the route, m/s
    float accel = 0;     // m/s² along the route
    float half_length = 2.3f;
    float half_width = 1.0f;
    Vec3 position;
    float across = 0;       // m/s to the right across the route
    float braking = 10.0f;  // m/s² with all the grip of the tyres at this speed
    int wheels_on_ground = 4;
    float upright = 1.0f;              // z of the axis through the roof
    std::vector<std::size_t> touches;  // racers it collided with in the last step
    float front_touch = 0;             // s that something has been touching its front (TouchTimer)
    float rear_touch = 0;
    bool human = false;
    bool backing = false;  // an opponent that backs out of a jam or an accident
    bool in_race = true;   // false: knocked out, nobody sees it any more
};

}  // namespace nfsu
