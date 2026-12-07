#include "game/ai_line.h"

namespace nfsu {

// Suchbreite 100 m: Auf TRACKB1008 liegen beide Fahrbahnen bis 80 m neben der Route. 2,5 m Abstand zu Rücksetzzonen,
// damit ein Auto neben der Linie nicht hineingerät (1006 bei 275 m). 2,4 m Abstand zu Wänden statt 1,6 m wie beim
// Prüffahrer: Die KI pendelt um ihre Linie, mit 1,6 m streifte sie an Engstellen die Wand (alle 32 Rennen zusammen
// 123 statt 74 Rücksetzungen). Der Start ist frei wählbar, weil ein Startplatz dicht an einer Wand stehen kann
// (1008 rückwärts).
RacingLine build_ai_corridor(const Route& route, const TrackCollision& collision, const std::vector<TrackZone>& zones,
                             Vec3 start, float from) {
    LineSettings settings;
    settings.half_width = 100.0f;
    settings.zone_margin = 2.5f;
    settings.clearance = 2.4f;
    settings.end_at_start = route.closed();
    settings.free_start = true;
    const float to = route.closed() ? from + route.length() : route.length();
    return build_racing_line(route, collision, zones, start, from, to, settings);
}

AiDriver::GroundAt ai_ground_probe(const TrackCollision& collision) {
    const TrackCollision* walls = &collision;
    return [walls](Vec3 p, float near_z, float& z) {
        SurfaceHit hit;
        if (!walls->surface_at(p.x, p.y, near_z + 2.0f, hit) || hit.height < near_z - 3.5f) return false;
        z = hit.height;
        std::vector<SphereContact> probe;
        return walls->sphere_contacts({p.x, p.y, z + 0.8f}, 1.6f, polygon_kind::Wall, probe) == 0;
    };
}

AiDriver::Visibility ai_wall_sight(const TrackCollision& collision) {
    const TrackCollision* walls = &collision;
    return [walls](Vec3 from, Vec3 to) {
        // Zwei Linien im Abstand der Autobreite, 0,7 m über dem Bezugspunkt; nur Flag-2-Wände.
        const Vec3 d = normalize(Vec3{to.x - from.x, to.y - from.y, 0});
        const Vec3 side = Vec3{-d.y, d.x, 0} * 0.9f;
        const Vec3 up{0, 0, 0.7f};
        SegmentHit hit;
        return !walls->sweep(from + side + up, to + side + up, polygon_kind::Wall, hit) &&
               !walls->sweep(from - side + up, to - side + up, polygon_kind::Wall, hit);
    };
}

std::function<bool(Vec3)> ai_road_probe(const TrackCollision& collision) {
    const TrackCollision* walls = &collision;
    return [walls](Vec3 p) {
        SurfaceHit hit;
        std::vector<SphereContact> probe;
        return walls->surface_at(p.x, p.y, p.z + 3.0f, hit) && hit.height > p.z - 3.0f &&
               walls->sphere_contacts({p.x, p.y, hit.height + 0.8f}, 1.2f, polygon_kind::Wall, probe) == 0;
    };
}

}  // namespace nfsu
