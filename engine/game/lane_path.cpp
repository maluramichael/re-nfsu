#include "game/lane_path.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace nfsu {
namespace {

// Eigene Werte: Querweg je Meter Fahrt beim Spurwechsel, und ab welchem Abstand ein Zielknoten eines Abzweigs als
// eigener Punkt zählt.
constexpr float kShiftPerMeter = 0.18f;
constexpr float kLinkSamePoint = 2.0f;
constexpr uint8_t kFollow = 2;      // Verbindung +0xc (0x583bb0)
constexpr uint8_t kFollowHalf = 4;  // kommt in den Daten nicht vor

float flat_length(Vec3 v) {
    return std::sqrt(v.x * v.x + v.y * v.y);
}

// Vorhandene Spur der Seite, die lane am nächsten liegt, -1 = keine.
int nearest_lane(const RoadSection& s, int side, int lane) {
    for (int d = 0; d < kTrafficLanes; ++d) {
        if (s.has_lane(side, lane - d)) return lane - d;
        if (s.has_lane(side, lane + d)) return lane + d;
    }
    return -1;
}

}  // namespace

LanePath::LanePath(const RoadNetwork& network, int section, int node, int side, int lane)
    : network_(&network), side_(side), lane_(lane), ended_(false) {
    from_ = {section, node};
    to_ = from_;
    Point next;
    if (successor(from_, next, nullptr)) {
        to_ = next;
        set_segment();
    } else {
        ended_ = true;
    }
}

const RoadSection& LanePath::section() const {
    return network_->sections[size_t(from_.section)];
}

const RoadSection& LanePath::next_section() const {
    return network_->sections[size_t(to_.section)];
}

Vec3 LanePath::point_of(const Point& p) const {
    const RoadSection& s = network_->sections[size_t(p.section)];
    const int lane = nearest_lane(s, side_, lane_);
    return s.nodes[size_t(p.node)].lane_point(side_, lane < 0 ? lane_ : lane);
}

// Nächster Knoten: an einem Knoten mit passender Richtung und Regel 2 zur Zielsektion, sonst der Nachbar; am
// Sektionsende ist Schluss.
bool LanePath::successor(const Point& p, Point& out, TrafficRandom* random) const {
    const RoadSection& s = network_->sections[size_t(p.section)];
    const RoadNode& node = s.nodes[size_t(p.node)];
    const int step = side_ == 0 ? 1 : -1;
    for (const uint8_t index : node.link) {
        if (index == 0xff) continue;
        const RoadLink& l = network_->links[index];
        if (int(l.side) != side_) continue;
        if (!(l.traffic_rule == kFollow || (l.traffic_rule == kFollowHalf && random && random->chance(0.5f)))) continue;
        Point target{network_->section_index[l.to_section], int(l.to_node)};
        // Sackgassen verweisen auf sich selbst.
        if (target.section == p.section && target.node == p.node) continue;
        const RoadSection& d = network_->sections[size_t(target.section)];
        if (!d.has_side(side_)) continue;
        // Liegt der Zielknoten auf dem Absprung (oder dahinter), geht es gleich zu seinem Nachbarn.
        const Vec3 gap = d.nodes[size_t(target.node)].position - node.position;
        const Vec3 t = node.travel(side_);
        if (flat_length(gap) < kLinkSamePoint || gap.x * t.x + gap.y * t.y <= 0) {
            target.node += step;
            if (target.node < 0 || target.node >= int(d.nodes.size())) continue;
        }
        out = target;
        return true;
    }
    const int k = p.node + step;
    if (k < 0 || k >= int(s.nodes.size())) return false;
    out = {p.section, k};
    return true;
}

void LanePath::set_segment() {
    const RoadSection& s = network_->sections[size_t(to_.section)];
    const int lane = nearest_lane(s, side_, lane_);
    if (lane >= 0) lane_ = lane;
    length_ = flat_length(point_of(to_) - point_of(from_));
}

bool LanePath::advance(float meters, TrafficRandom* random) {
    if (ended_) return false;
    const float shift = flat_length(shift_);
    if (shift > 0) shift_ = shift_ * ((std::max)(0.0f, shift - meters * kShiftPerMeter) / shift);
    along_ += meters;
    // Zähler gegen Schleifen aus Abschnitten ohne Länge.
    for (int guard = 0; along_ >= length_ && guard < 64; ++guard) {
        Point next;
        if (!successor(to_, next, random)) {
            along_ = length_;
            ended_ = true;
            return false;
        }
        along_ -= length_;
        from_ = to_;
        to_ = next;
        set_segment();
    }
    return true;
}

bool LanePath::change_lane(int lane) {
    if (!network_ || ended_ || !section().has_lane(side_, lane) || !next_section().has_lane(side_, lane)) return false;
    const Vec3 before = position();
    const float t = length_ > 0 ? along_ / length_ : 0.0f;
    lane_ = lane;
    length_ = flat_length(point_of(to_) - point_of(from_));
    along_ = t * length_;
    shift_ = {};
    const Vec3 after = position();
    shift_ = {before.x - after.x, before.y - after.y, 0};
    return true;
}

Vec3 LanePath::position() const {
    const Vec3 a = point_of(from_), b = point_of(to_);
    const float t = length_ > 0 ? std::clamp(along_ / length_, 0.0f, 1.0f) : 0.0f;
    return a + (b - a) * t + shift_;
}

Vec3 LanePath::direction() const {
    const float t = length_ > 0 ? std::clamp(along_ / length_, 0.0f, 1.0f) : 0.0f;
    const Vec3 a = node_of(from_).travel(side_), b = node_of(to_).travel(side_);
    Vec3 d = normalize(a + (b - a) * t);
    // Am letzten Knoten ist die Richtung zum Nachbarn leer.
    if (flat_length(d) < 0.5f) {
        const Vec3 chord = point_of(to_) - point_of(from_);
        d = normalize({chord.x, chord.y, 0});
    }
    const float shift = flat_length(shift_);
    if (shift > 0.05f) d = normalize(d - shift_ * (kShiftPerMeter / shift));
    return d;
}

float LanePath::slope() const {
    return length_ > 0.1f ? (node_of(to_).position.z - node_of(from_).position.z) / length_ : 0.0f;
}

float LanePath::speed_limit() const {
    const RoadSection& s = network_->sections[size_t(from_.section)];
    const int lane = nearest_lane(s, side_, lane_);
    return lane < 0 ? 0.0f : node_of(from_).speed(side_, lane);
}

float LanePath::road_distance(float route_length, bool closed) const {
    const float a = node_of(from_).route_distance;
    float d = node_of(to_).route_distance - a;
    if (closed && route_length > 0) {
        if (d > route_length * 0.5f) d -= route_length;
        if (d < -route_length * 0.5f) d += route_length;
    }
    const float t = length_ > 0 ? std::clamp(along_ / length_, 0.0f, 1.0f) : 0.0f;
    float out = a + d * t;
    if (closed && route_length > 0) out -= route_length * std::floor(out / route_length);
    return out;
}

}  // namespace nfsu
