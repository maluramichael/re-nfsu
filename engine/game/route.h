#pragma once
// Die Rennroute als Polylinie mit Streckenmaß: Projektion von Positionen auf die Route (Fortschritt),
// Punkt bei einer Strecke, vorzeichenbehafteter Abstand auf Rundkursen.
//
// Vorbild: TrackPath in Speed.exe (Caliko06 docs/re/track.md "Route", Dekompilat 0x443630 FindNearestNode,
// 0x443920 NeighbourNodes, 0x443a10 UpdateCursor, 0x443c90 PointAtDistance, 0x443d60 WrapDistance).
// Abweichung: Das Spiel legt einen Spline durch die Knoten (0x4432a0, Basis 0x59c850) und sucht den
// Splineparameter. Hier wird linear zwischen den Knoten interpoliert; das Streckenmaß kommt trotzdem aus den
// Knoten (+0x10), damit Prozentwerte und Zonenstrecken zum Original passen.
#include <vector>

#include "assets/track_data.h"
#include "core/math.h"

namespace nfsu {

// Ergebnis einer Projektion oder Abfrage, alles in Fahrtrichtung des Rennens.
struct RouteSample {
    float distance = 0;   // Strecke ab Routenanfang in Fahrtrichtung, 0..length
    float fraction = 0;   // distance / length, wie car+0x810 im Spiel (0x443a10 schreibt Cursor +0x10)
    Vec3 point;           // nächster Punkt auf der Route (z = 0, die Route ist eben)
    Vec3 tangent;         // Fahrtrichtung der Route an dieser Stelle (Einheitsvektor, z = 0)
    float lateral = 0;    // Abstand quer zur Route entlang lateral_axis(tangent), wie 0x443c90
    float off_route = 0;  // Betrag des Abstands zur Route in x/y
    int segment = -1;     // Index des Teilstücks (für den Cursor)
};

// Mitte der Straße und Einheitsvektor quer dazu.
struct RoadPoint {
    Vec3 center, across;
};

// Querachse zur Fahrtrichtung, so wie 0x443c90 seitlich versetzt: (ty, -tx).
// Bewusst nicht "links" oder "rechts" genannt, weil die Händigkeit der Welt in dieser Engine noch offen ist.
inline Vec3 lateral_axis(Vec3 tangent) {
    return {tangent.y, -tangent.x, 0.0f};
}

class Route {
public:
    // path_index: Zeile in TrackData::paths (jede Strecke hat genau eine, track.md).
    Route(const TrackData& data, bool reverse, size_t path_index = 0);

    bool closed() const { return closed_; }
    bool reverse() const { return reverse_; }
    float length() const { return length_; }
    size_t segment_count() const { return seg_.size(); }

    // Nächster Punkt über alle Teilstücke (wie FindNearestNode 0x443630, aber auf den Teilstücken).
    RouteSample project(Vec3 p) const;
    // Nur Teilstücke in der Nähe von hint (±window), für den Cursor. hint < 0 sucht global.
    RouteSample project_near(Vec3 p, int hint, int window) const;

    // Punkt bei Strecke distance (in Fahrtrichtung) mit seitlichem Versatz (0x443c90). Rundkurse wickeln.
    RouteSample at(float distance, float lateral = 0) const;
    // Wie at(), aber auf einer Catmull-Rom-Kurve durch die Knoten statt auf der Polylinie. Näher an der
    // Straßenmitte des Spiels, das ebenfalls einen Spline legt (0x4432a0; dessen Basis 0x59c850 ist nicht
    // nachgebaut, I). Für die KI-Linie; Fortschritt und Prozentwerte bleiben bei at()/project().
    // Zwischen zwei Knoten wird nach Bogenlänge der Kurve aufgeteilt, nicht nach dem Kurvenparameter, damit der Punkt
    // in Fahrtrichtung dort liegt, wo auch at() ihn hat.
    RouteSample smooth_at(float distance, float lateral = 0) const;

    // a - b, auf Rundkursen in (-length/2, length/2] gewickelt (0x443d60).
    float wrap_distance(float a, float b) const;

    // Knoten in Fahrtrichtung: Position und Strecke (für Zurücksetzen auf einen Knoten, 0x4314a0).
    size_t node_count() const { return pts_.size(); }
    Vec3 node_position(size_t i) const { return pts_[i]; }
    float node_distance(size_t i) const;  // in Fahrtrichtung
    Vec3 node_tangent(size_t i) const;    // Richtung des Teilstücks ab diesem Knoten (in Fahrtrichtung)

private:
    struct Segment {
        size_t a, b;   // Knotenindizes in pts_
        float d0, d1;  // Vorwärtsstrecke an a und b (d1 > d0)
        Vec3 dir;      // Vorwärtsrichtung a -> b
        float len;     // Länge in x/y
    };
    static constexpr int kArcSamples = 16;  // Stützstellen der Bogenlängentabelle je Teilstück
    RouteSample sample_segment(size_t s, float t, Vec3 p) const;
    void spline(size_t s, float t, Vec3& pos, Vec3& tan) const;  // Catmull-Rom auf Teilstück s, vorwärts
    float spline_param(size_t s, float f) const;                 // Streckenanteil f -> Kurvenparameter
    float to_race(float forward_distance) const;
    // Teilstück und Parameter t für eine Strecke in Fahrtrichtung.
    void locate(float distance, size_t& segment, float& t) const;

    std::vector<Vec3> pts_;
    std::vector<float> dist_;  // Vorwärtsstrecke je Knoten
    std::vector<Segment> seg_;
    std::vector<float> arc_;  // je Teilstück kArcSamples + 1 Bogenlängen der Kurve ab dem Anfangsknoten
    float length_ = 0;
    bool closed_ = false;
    bool reverse_ = false;
};

// Folgt einer Position über die Zeit wie TrackPath::UpdateCursor 0x443a10: sucht nahe am letzten Teilstück,
// global erst, wenn der Punkt mehr als 128 m (0x6cc7c4) gesprungen ist oder noch keiner bekannt ist.
class RouteCursor {
public:
    RouteSample update(const Route& route, Vec3 p);
    void reset() { segment_ = -1; }

private:
    int segment_ = -1;
    Vec3 last_;
};

// Straße meters voraus von from (Mitte und Querrichtung), für die Sprungkamera. false, wenn from abseits der Route
// liegt (Abkürzung).
bool road_ahead(const Route& route, Vec3 from, float meters, RoadPoint& out);

}  // namespace nfsu
