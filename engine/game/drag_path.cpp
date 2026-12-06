#include "game/drag_path.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nfsu {
namespace {

constexpr float kCarHalf = 1.3f;    // m: halbe Autobreite mit Rand
constexpr float kProbeHeight = 0.7f;
constexpr float kStepUp = 3.0f;     // m: so viel höher darf der Boden eines Schritts liegen
constexpr float kMoveCost = 1.0f;   // je Zelle quer
constexpr float kLaneCost = 0.4f;   // je m neben der nächsten Spur und Schritt
constexpr float kNoLaneCost = 6.0f; // höchstens so viel
// Abstand zu Hindernissen, damit die Linie früh ausweicht (die Autos hinken ihr nach).
constexpr int kClearSteps = 8;      // so viele Schritte geradeaus frei gelten als offen (96 m)
constexpr float kNearCost = 1.5f;   // je fehlendem Schritt
constexpr float kSideCost = 8.0f;   // Hindernis 1 m daneben
constexpr float kBlocked = std::numeric_limits<float>::infinity();

}  // namespace

int DragPath::column(float distance) const {
    return std::clamp(int((distance - from_) / kStep + 0.5f), 0, steps_ - 1);
}

int DragPath::cell(float lateral) { return std::clamp(int((lateral + kHalf) / kCell + 0.5f), 0, kCells - 1); }

DragPath::DragPath(const Route& route, const TrackCollision& walls, const DragLanes& lanes, float from, float to)
    : from_(from), steps_((std::max)(2, int((to - from) / kStep) + 1)) {
    const size_t total = size_t(steps_) * kCells;
    // Bodenhöhe je Zelle, entlang der Strecke mitgeführt (Brücken und Rampen).
    std::vector<float> z(total, 0);
    std::vector<char> ground(total, 0);
    std::vector<Vec3> point(total), side(static_cast<size_t>(steps_));
    float centre = 0;
    {
        const Vec3 p = route.at(from).point;
        walls.ground_height_at(p.x, p.y, centre);
    }
    for (int k = 0; k < steps_; ++k) {
        const float s = from + float(k) * kStep;
        SurfaceHit hit;
        const Vec3 mid = route.at(s).point;
        if (walls.surface_at(mid.x, mid.y, centre + kStepUp, hit)) centre = hit.height;
        side[size_t(k)] = lateral_axis(route.at(s).tangent) * kCarHalf;
        for (int j = 0; j < kCells; ++j) {
            const size_t n = size_t(k) * kCells + size_t(j);
            const Vec3 p = route.at(s, float(j) * kCell - kHalf).point;
            const float near = k > 0 && ground[n - kCells] ? z[n - kCells] : centre;
            if (walls.surface_at(p.x, p.y, near + kStepUp, hit)) {
                ground[n] = 1;
                z[n] = hit.height;
                point[n] = {p.x, p.y, hit.height + kProbeHeight};
            }
        }
    }
    auto free_edge = [&](int k, int j, int to_cell) {
        const size_t a = size_t(k) * kCells + size_t(j), b = size_t(k + 1) * kCells + size_t(to_cell);
        if (!ground[a] || !ground[b] || std::fabs(z[a] - z[b]) > kStepUp) return false;
        SegmentHit hit;
        const Vec3 sa = side[size_t(k)], sb = side[size_t(k + 1)];
        return !walls.sweep(point[a], point[b], polygon_kind::Wall, hit) &&
               !walls.sweep(point[a] - sa, point[b] - sb, polygon_kind::Wall, hit) &&
               !walls.sweep(point[a] + sa, point[b] + sb, polygon_kind::Wall, hit) &&
               !walls.sweep(point[b] - sb, point[b] + sb, polygon_kind::Wall, hit);
    };

    // Wie weit es aus jeder Zelle geradeaus frei weitergeht, in Schritten.
    std::vector<int> clear(total, 0);
    for (int j = 0; j < kCells; ++j) clear[size_t(steps_ - 1) * kCells + size_t(j)] = kClearSteps;
    for (int k = steps_ - 2; k >= 0; --k)
        for (int j = 0; j < kCells; ++j)
            if (free_edge(k, j, j))
                clear[size_t(k) * kCells + size_t(j)] =
                    (std::min)(kClearSteps, 1 + clear[size_t(k + 1) * kCells + size_t(j)]);
    auto penalty = [&](int k, int j) {
        float p = kNearCost * float(kClearSteps - clear[size_t(k) * kCells + size_t(j)]);
        for (const int t : {j - 2, j + 2})
            if (t < 0 || t >= kCells || clear[size_t(k) * kCells + size_t(t)] == 0) p += kSideCost;
        return p;
    };

    cost_.assign(total, kBlocked);
    next_.assign(total, 0);
    for (int j = 0; j < kCells; ++j)
        if (ground[size_t(steps_ - 1) * kCells + size_t(j)]) cost_[size_t(steps_ - 1) * kCells + size_t(j)] = 0;
    for (int k = steps_ - 2; k >= 0; --k) {
        const std::vector<float> here = lanes.at(from + float(k) * kStep);
        for (int j = 0; j < kCells; ++j) {
            float off = kNoLaneCost;
            for (float l : here) off = (std::min)(off, std::fabs(l - (float(j) * kCell - kHalf)));
            const size_t n = size_t(k) * kCells + size_t(j);
            for (int m = -kReach; m <= kReach; ++m) {
                const int t = j + m;
                if (t < 0 || t >= kCells) continue;
                const float c = cost_[size_t(k + 1) * kCells + size_t(t)] + kMoveCost * float(std::abs(m)) + kLaneCost * off +
                                penalty(k + 1, t);
                if (c < cost_[n] && free_edge(k, j, t)) {
                    cost_[n] = c;
                    next_[n] = int8_t(m);
                }
            }
        }
    }
}

bool DragPath::open(float distance, float lateral) const {
    return cost_[size_t(column(distance)) * kCells + size_t(cell(lateral))] < kBlocked;
}

float DragPath::aim(float distance, float lateral, float ahead) const {
    int k = column(distance);
    int j = cell(lateral);
    // Ohne Weg aus dieser Zelle: die nächste Zelle mit Weg.
    for (int d = 1; d < kCells && !(cost_[size_t(k) * kCells + size_t(j)] < kBlocked); ++d) {
        for (const int t : {cell(lateral) - d, cell(lateral) + d})
            if (t >= 0 && t < kCells && cost_[size_t(k) * kCells + size_t(t)] < kBlocked) {
                j = t;
                break;
            }
    }
    for (int n = int(ahead / kStep + 0.5f); n > 0 && k < steps_ - 1; --n) j += next_[size_t(k++) * kCells + size_t(j)];
    return float(j) * kCell - kHalf;
}

}  // namespace nfsu
