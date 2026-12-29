#include "game/drag_lanes.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

constexpr uint32_t kRoadSections = 0x34121;
constexpr size_t kSectionHead = 0x27c;
constexpr size_t kNodeSize = 0x88;
constexpr int kLanesPerSide = 6;

// Eigene Werte der Auswahl.
constexpr float kParallel = 0.95f;  // Straßenrichtung gegen Routenrichtung: nur Spuren entlang der Strecke
constexpr float kCorridor = 16.0f;  // m quer zur Route
constexpr float kWindow = 15.0f;    // m längs: Knotenabstand rund 13 m
constexpr float kSameLane = 1.6f;   // m: näher beieinander ist es dieselbe Spur (Spurbreite 3.5)

}  // namespace

DragLanes::DragLanes(const ChunkFile& trackb, const Route& route) {
    trackb.walk([&](const Chunk& chunk, int) {
        if (chunk.id != kRoadSections) return;
        const ByteView p = chunk.payload;
        for (size_t at = 0; at + kSectionHead <= p.size;) {
            const int count = p.read<int16_t>(at + 0x10);
            if (count < 0 || at + kSectionHead + size_t(count) * kNodeSize > p.size) break;
            for (int n = 0; n < count; ++n) {
                const size_t node = at + kSectionHead + size_t(n) * kNodeSize;
                const Vec3 pos{p.read<float>(node), p.read<float>(node + 4), p.read<float>(node + 8)};
                for (int side = 0; side < 2; ++side) {
                    const float dx = p.read<float>(node + 0xc + size_t(side) * 8);
                    const float dy = p.read<float>(node + 0x10 + size_t(side) * 8);
                    for (int lane = 0; lane < kLanesPerSide; ++lane) {
                        if (p.data[at + 0x270 + size_t(side * kLanesPerSide + lane)] == 0) continue;
                        const size_t field = node + 0x52 + size_t(side * kLanesPerSide + lane) * 2;
                        const float off = float(p.read<int16_t>(field)) / 256.0f;
                        const RouteSample s = route.project({pos.x + dy * off, pos.y - dx * off, pos.z});
                        if (std::fabs(dx * s.tangent.x + dy * s.tangent.y) < kParallel) continue;
                        if (std::fabs(s.lateral) > kCorridor) continue;
                        points_.push_back({s.distance, s.lateral, side, lane});
                    }
                }
            }
            at += kSectionHead + size_t(count) * kNodeSize;
        }
    });
    std::sort(points_.begin(), points_.end(), [](const Point& a, const Point& b) { return a.distance < b.distance; });
}

std::vector<float> DragLanes::at(float distance) const {
    const auto from = std::lower_bound(points_.begin(), points_.end(), distance - kWindow,
                                       [](const Point& a, float d) { return a.distance < d; });
    std::vector<float> lats;
    for (auto it = from; it != points_.end() && it->distance <= distance + kWindow; ++it) lats.push_back(it->lateral);
    std::sort(lats.begin(), lats.end());
    std::vector<float> lanes;
    for (size_t i = 0; i < lats.size();) {
        size_t k = i + 1;
        float sum = lats[i];
        while (k < lats.size() && lats[k] - lats[k - 1] < kSameLane && lats[k] - lats[i] < 2 * kSameLane)
            sum += lats[k++];
        lanes.push_back(sum / float(k - i));
        i = k;
    }
    return lanes;
}

float DragLanes::nearest(float distance, float lateral) const {
    float best = lateral, gap = 1e9f;
    for (float l : at(distance))
        if (std::fabs(l - lateral) < gap) gap = std::fabs(l - lateral), best = l;
    return best;
}

int DragLanes::number(float distance, float lateral, bool backwards) const {
    int best = -1;
    float gap = 1e9f;
    for (const Point& p : points_) {
        if (std::fabs(p.distance - distance) > kWindow || p.side != int(backwards)) continue;
        const float away = std::fabs(p.lateral - lateral);
        if (away < gap) gap = away, best = p.number;
    }
    return best;
}

}  // namespace nfsu
