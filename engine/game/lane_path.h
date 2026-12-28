#pragma once
// Zeiger auf einer Verkehrsspur im Straßennetz (assets/road_network): Position auf der Spurmitte, Weiterfahren mit
// den Abzweigregeln des Verkehrs (Verbindung 0x34122 +0xc, 0x583bb0; Sprung zur Zielsektion 0x5a53c0) und
// Spurwechsel. Dazu der Zufallsgenerator des Verkehrs. docs/module-traffic.md.
#include <cstdint>

#include "assets/road_network.h"
#include "core/math.h"

namespace nfsu {

// Eigener Generator (xorshift32), damit ein Lauf bei festem Startwert gleich ist.
class TrafficRandom {
public:
    explicit TrafficRandom(uint32_t seed = 1) : state_(seed * 2654435761u | 1u) {}
    float unit() {  // 0 bis unter 1
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return float(state_ % 100000u) / 100000.0f;
    }
    int below(int n) { return n > 1 ? int(unit() * float(n)) : 0; }  // 0..n-1
    bool chance(float p) { return unit() < p; }

private:
    uint32_t state_;
};

class LanePath {
public:
    LanePath() = default;
    // Steht auf dem Knoten node der Sektion mit Index section und fährt in Richtung side (0 Knotenreihenfolge).
    // network muss den Zeiger überleben.
    LanePath(const RoadNetwork& network, int section, int node, int side, int lane);

    // Meter weiterfahren. false, wenn die Straße zu Ende ist (der Zeiger bleibt dann am Ende). random: für Abzweige
    // mit Regel 4; nullptr folgt ihnen nicht (Vorausschau).
    bool advance(float meters, TrafficRandom* random = nullptr);
    // Auf eine andere Spur derselben Seite. false, wenn die Sektion sie nicht hat. Der Querversatz baut sich über die
    // Fahrstrecke ab.
    bool change_lane(int lane);
    // Den Rest eines Spurwechsels verwerfen (Vorausschau auf die Zielspur).
    void settle() { shift_ = {}; }

    Vec3 position() const;
    Vec3 direction() const;     // waagrechter Einheitsvektor in Fahrtrichtung
    float slope() const;        // Höhenänderung je Meter
    float speed_limit() const;  // Spurtempo in m/s, 0 = keine Angabe
    // Strecke +0x38 der Knoten, dazwischen anteilig; wrap bringt die Differenz auf Rundkursen in (-L/2, L/2].
    float road_distance(float route_length, bool closed) const;

    bool ended() const { return ended_; }
    int side() const { return side_; }
    int lane() const { return lane_; }
    // Zuletzt passierter Knoten.
    const RoadSection& section() const;
    int node() const { return from_.node; }
    // Nächster Knoten und die Strecke bis dorthin (für Kreuzungen).
    const RoadSection& next_section() const;
    int next_node() const { return to_.node; }
    float to_next() const { return length_ - along_; }
    float since_node() const { return along_; }
    // From the middle of a segment on the next node is the closest one (0x5a67d0).
    bool next_is_closest() const { return since_node() > to_next(); }

private:
    struct Point {
        int section = 0;  // Index in network->sections
        int node = 0;
    };
    const RoadNode& node_of(const Point& p) const {
        return network_->sections[size_t(p.section)].nodes[size_t(p.node)];
    }
    Vec3 point_of(const Point& p) const;
    bool successor(const Point& p, Point& out, TrafficRandom* random) const;
    void set_segment();

    const RoadNetwork* network_ = nullptr;
    Point from_, to_;
    int side_ = 0;
    int lane_ = 0;
    float along_ = 0, length_ = 0;
    Vec3 shift_;  // Rest des Spurwechsels
    bool ended_ = true;
};

}  // namespace nfsu
