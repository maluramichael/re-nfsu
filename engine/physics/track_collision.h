#pragma once
#include <cstdint>
#include <utility>
#include <vector>

#include "assets/collision.h"
#include "physics/ground.h"

namespace nfsu {

// Arten von Kollisionspolygonen für Filter (Bitmaske). Einteilung wie GroundQuery::RefillCache 0x4407b0:
// Boden = (flags & 0x0a) == 0, danach Flag 2, danach Flag 8.
namespace polygon_kind {
constexpr unsigned Ground = 1;   // befahrbar
constexpr unsigned Wall = 2;     // Flag 2, in den Daten senkrecht (Test collision_polygons_all)
constexpr unsigned Flag8 = 4;    // Flag 8, in den Daten meist nach unten gerichtet (Decken, Unterseiten)
constexpr unsigned Solid = Wall | Flag8;
constexpr unsigned All = Ground | Wall | Flag8;
}  // namespace polygon_kind

unsigned polygon_kind_of(const CollisionPolygon& p);

// Fläche unter einem Punkt, mit allem, was die Physik über GroundHit hinaus brauchen kann.
struct SurfaceHit {
    float height = 0;
    Vec3 normal = {0, 0, 1};
    uint32_t polygon = 0;  // Index in CollisionData::polygons()
    uint8_t flags = 0;
    uint8_t surface = 0;   // Zeilenbyte +2, 0x440a40 gibt es als Oberflächenart zurück (Bedeutung offen)
};

// Erster Schnitt einer Strecke from -> to mit einem Polygon.
struct SegmentHit {
    float t = 0;       // 0..1 entlang der Strecke
    Vec3 point;
    Vec3 normal;       // zur Seite von from gedreht
    uint32_t polygon = 0;
    uint8_t flags = 0;
};

// Eindringen einer Kugel in ein Polygon.
struct SphereContact {
    Vec3 point;        // nächster Punkt auf dem Polygon
    Vec3 normal;       // vom Polygon zur Kugelmitte, Länge 1
    float depth = 0;   // Radius minus Abstand
    uint32_t polygon = 0;
    uint8_t flags = 0;
};

// Streckenkollision einer TRACKB-Datei. Implementiert GroundSource für die Fahrphysik.
// Abläufe nach Caliko06 track.md "Flow" Punkt 5: GroundQuery::FindSurfaceBelow 0x440a40, QueryBox 0x441c10,
// Kantentest 0x4400e0, Strecke gegen Polygon 0x440450 / 0x440200.
class TrackCollision final : public GroundSource {
public:
    explicit TrackCollision(CollisionData data) : data_(std::move(data)) {}
    static TrackCollision load(const ChunkFile& trackb) { return TrackCollision(CollisionData::load(trackb)); }

    // GroundSource: höchste Bodenfläche unter p bis p.z + 1.0 (0x440a40, Konstante 0x6cc7bc = 1.0).
    // is_wall ist gesetzt, wenn die gefundene Fläche steiler ist als kSteepNormalZ (eigene Regel, siehe unten).
    bool query(const Vec3& p, GroundHit& out) const override;

    // Wie query, mit Polygon, Flags und Oberflächenart.
    bool surface_below(const Vec3& p, SurfaceHit& out) const { return surface_at(p.x, p.y, p.z + kStepUp, out); }

    // Höchste Bodenfläche bei (x, y) mit Höhe unter max_z (streng kleiner, wie 0x440a40).
    bool surface_at(float x, float y, float max_z, SurfaceHit& out) const;

    // Höchste Bodenfläche bei (x, y) ohne Höhengrenze, wie GroundQuery::HasGroundAt 0x440ce0 (z = 99999.1).
    // Für Startaufstellung und Rückfall, wenn query unter dem Auto nichts findet (0x440a40 sucht dann im
    // zweiten Durchgang ebenfalls ohne Grenze).
    bool ground_height_at(float x, float y, float& z) const;

    // Erster Schnitt der Strecke from -> to mit Polygonen der Arten kinds (polygon_kind). Für Wandkontakt
    // entlang einer Bewegung; 0x440e00 zerlegt dafür in Stücke von 30 m (0x6b7828), hier unnötig.
    bool sweep(const Vec3& from, const Vec3& to, unsigned kinds, SegmentHit& out) const;

    // Alle Polygone der Arten kinds, in die eine Kugel eindringt. Liefert die Anzahl, out wird ersetzt.
    size_t sphere_contacts(const Vec3& center, float radius, unsigned kinds, std::vector<SphereContact>& out) const;

    const CollisionData& data() const { return data_; }

    static constexpr float kStepUp = 1.0f;
    // Annahme (nicht aus Speed.exe): Bodenflächen mit Normale z unter 0.5 (steiler als 60 Grad) meldet query als
    // Wand. Das Spiel kennt diese Unterscheidung bei Bodenpolygonen nicht.
    static constexpr float kSteepNormalZ = 0.5f;

private:
    CollisionData data_;
};

}  // namespace nfsu
