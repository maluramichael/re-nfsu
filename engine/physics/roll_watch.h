#pragma once
// Stellen, an denen ein Auto auf der Seite oder dem Dach liegt (#3994): ab 45 Grad Rollwinkel, zu Ende wieder unter
// 30 Grad. Gemessen wird gegen die Waagerechte, eine Schräge der Strecke zählt also mit.
#include <algorithm>
#include <cmath>

#include "core/sim_math.h"
#include "physics/vehicle.h"

namespace nfsu {

inline constexpr float kRollSpotBegin = 45.0f;
inline constexpr float kRollSpotEnd = 30.0f;

// 0 = auf den Rädern, 90 = auf der Seite, 180 = auf dem Dach.
inline float roll_degrees(const Vehicle& v) {
    return sim::atan2(std::fabs(v.left().z), v.up().z) * 57.29578f;
}

struct RollSpot {
    double start = 0, end = 0;  // Zeit des Aufrufers in s
    float peak = 0;             // größter Rollwinkel in Grad
    float speed = 0;            // Tempo beim Beginn in m/s
    Vec3 pos;                   // Ort beim Beginn
};

class RollWatch {
public:
    // true, wenn mit diesem Schritt eine Stelle endet (spot()).
    bool update(const Vehicle& v, double time) {
        const float roll = roll_degrees(v);
        if (!open_) {
            if (roll < kRollSpotBegin) return false;
            open_ = true;
            spot_ = {time, time, roll, v.speed(), v.position()};
            return false;
        }
        spot_.end = time;
        spot_.peak = (std::max)(spot_.peak, roll);
        if (roll >= kRollSpotEnd) return false;
        open_ = false;
        return true;
    }
    // Rennende: true, wenn noch eine Stelle offen war.
    bool finish() {
        const bool open = open_;
        open_ = false;
        return open;
    }
    const RollSpot& spot() const { return spot_; }

private:
    RollSpot spot_;
    bool open_ = false;
};

}  // namespace nfsu
