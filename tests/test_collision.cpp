// Streckenkollision (TRACKB 0x34130..0x34134) gegen alle 31 TRACKB-Dateien.
// Erwartungen aus Caliko06 docs/re/assets.md (Chunks in 31 Dateien) und track.md "Structures" / "Flow" Punkt 5.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/collision.h"
#include "assets/track.h"
#include "built_track.h"
#include "check.h"
#include "core/file.h"
#include "game/racing_line.h"
#include "physics/car_info.h"
#include "physics/convex_hull.h"
#include "physics/ground.h"
#include "physics/road_contacts.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

const char* const kTracks[] = {"1001", "1002", "1003", "1004", "1005", "1006", "1007", "1008", "1099", "1102", "1103",
                               "1104", "1105", "1106", "1107", "1108", "1109", "1201", "1202", "1206", "1207", "1210",
                               "1214", "1301", "1302", "1303", "1304", "1305", "1306", "1307", "1308"};

std::string trackb_path(const std::string& game_dir, const std::string& id) {
    return path_join(game_dir, "Tracks/TRACKB" + id + ".lzc");
}

std::string fmt(const char* f, double a, double b = 0, double c = 0) {
    char buf[160];
    std::snprintf(buf, sizeof buf, f, a, b, c);
    return buf;
}

// Trennachsentest in xy: schneidet das Polygon das Rechteck [x0, x1] x [y0, y1]?
bool polygon_hits_square(const CollisionPolygon& p, float x0, float y0, float x1, float y1) {
    if (p.max_x < x0 || p.min_x > x1 || p.max_y < y0 || p.min_y > y1) return false;
    const float sx[4] = {x0, x1, x1, x0}, sy[4] = {y0, y0, y1, y1};
    for (int i = 0; i < p.vertex_count; ++i) {
        const Vec3& a = p.v[i];
        const Vec3& b = p.v[(i + 1) % p.vertex_count];
        const float ax = b.y - a.y, ay = a.x - b.x;  // Kantennormale
        if (ax == 0 && ay == 0) continue;
        float pmin = 1e30f, pmax = -1e30f, smin = 1e30f, smax = -1e30f;
        for (int k = 0; k < p.vertex_count; ++k) {
            const float v = p.v[k].x * ax + p.v[k].y * ay;
            pmin = std::fmin(pmin, v), pmax = std::fmax(pmax, v);
        }
        for (int k = 0; k < 4; ++k) {
            const float v = sx[k] * ax + sy[k] * ay;
            smin = std::fmin(smin, v), smax = std::fmax(smax, v);
        }
        if (pmax < smin || smax < pmin) return false;
    }
    return true;
}

}  // namespace

NFSU_TEST_DATA(collision_trackb1001) {
    const ChunkFile file = ChunkFile::load(trackb_path(game_dir, "1001"));
    const CollisionData d = CollisionData::load(file);
    // Polygonzahl = Chunkgröße >> 5 (Lader 0x441380). 0x34132 in TRACKB1001 ist 0x5fba0 Byte groß.
    check(d.polygons().size() == 0x5fba0 / 32,
          "TRACKB1001: " + std::to_string(d.polygons().size()) + " Polygone (erwartet 12253)");
    check(d.cells().size() == 516 && d.index().size() == 17158, "TRACKB1001: " + std::to_string(d.cells().size()) +
                                                                    " Zellen, " + std::to_string(d.index().size()) +
                                                                    " widx-Einträge");
    // Erstes Polygon nach dem Platzhalter: Viereck bei (992.875, -1609.88), z um 16.1, Normale nach oben.
    const CollisionPolygon& p = d.polygons()[1];
    check(p.vertex_count == 4 && p.v[0].x == 992.875f && p.v[0].y == -1609.875f &&
              std::fabs(p.v[0].z - 16.109f) < 0.001f && p.normal.z > 0.99f,
          "TRACKB1001: Polygon 1 dekodiert " + fmt("(%.3f %.3f %.3f)", p.v[0].x, p.v[0].y, p.v[0].z));
}

NFSU_TEST_DATA(collision_polygons_all) {
    size_t total = 0, files = 0, bad_count = 0, bad_box = 0, bad_tri = 0, bad_wall = 0, unreachable = 0, incomplete = 0,
           off_center = 0, bad_full_wall = 0;
    for (const char* id : kTracks) {
        const std::string path = trackb_path(game_dir, id);
        if (!file_exists(path)) {
            check(false, std::string("Datei fehlt: TRACKB") + id + ".lzc");
            continue;
        }
        const ChunkFile file = ChunkFile::load(path);
        const CollisionData d = CollisionData::load(file);  // wirft, wenn ein Chunk fehlt oder ein Index falsch ist
        ++files;
        for (const Chunk& c : file.top_level())
            if (c.id == 0x34132 && c.payload.size / 32 != d.polygons().size()) ++bad_count;
        for (size_t i = 0; i < d.polygons().size(); ++i) {
            const CollisionPolygon& p = d.polygons()[i];
            // Auswahlbyte +1 nennt genau die Ecken mit min/max (0x43ff30 baut daraus das Rechteck des Körpers).
            float mnx = p.v[0].x, mxx = p.v[0].x, mny = p.v[0].y, mxy = p.v[0].y;
            for (int k = 1; k < 4; ++k) {
                mnx = std::fmin(mnx, p.v[k].x), mxx = std::fmax(mxx, p.v[k].x);
                mny = std::fmin(mny, p.v[k].y), mxy = std::fmax(mxy, p.v[k].y);
            }
            if (mnx != p.min_x || mxx != p.max_x || mny != p.min_y || mxy != p.max_y) ++bad_box;
            // Dreieck (ohne Flag 0x10): vierte Ecke gleich der dritten, damit schließt Kante v3v0 in 0x4400e0.
            if (p.vertex_count == 3 && (p.v[3].x != p.v[2].x || p.v[3].y != p.v[2].y || p.v[3].z != p.v[2].z))
                ++bad_tri;
            if ((p.flags & collision_flag::Wall) && std::fabs(p.normal.z) >= 0.1f) ++bad_wall;
            // Flag 4 kommt nur an Wänden vor und streckt sie über die ganze Welthöhe: z = +-127 mal 4.
            if (p.flags & collision_flag::ZTimes4) {
                float lo = p.v[0].z, hi = p.v[0].z;
                for (int k = 1; k < p.vertex_count; ++k) lo = std::fmin(lo, p.v[k].z), hi = std::fmax(hi, p.v[k].z);
                if (!(p.flags & collision_flag::Wall) || lo > -500.0f || hi < 500.0f) ++bad_full_wall;
            }
        }
        total += d.polygons().size();
        // Jede Zelle außer Zeile 0 ist über den Quadtree an ihrer eigenen Position erreichbar, und x, y ist die
        // Zellmitte (x - 16 Vielfaches von 32).
        for (size_t i = 1; i < d.cells().size(); ++i) {
            const CollisionCell& c = d.cells()[i];
            if (d.find_cell(c.x, c.y) != &c) ++unreachable;
            if (std::fmod(c.x - 16.0f, 32.0f) != 0 || std::fmod(c.y - 16.0f, 32.0f) != 0) ++off_center;
        }
        // Jedes Polygon steht in der Liste jeder Zelle, deren Quadrat seine Fläche schneidet (Grundlage für
        // surface_at). Polygone, die eine Zelle nur mit dem Rechteck streifen, fehlen dort (in 1001: 237 Paare).
        std::vector<std::vector<uint8_t>> listed(d.cells().size());
        for (size_t ci = 0; ci < d.cells().size(); ++ci) {
            listed[ci].assign(d.polygons().size(), 0);
            const CollisionCell& c = d.cells()[ci];
            for (uint32_t k = c.first; k < c.first + c.count; ++k) listed[ci][d.index()[k]] = 1;
        }
        for (size_t i = 1; i < d.polygons().size(); ++i) {
            const CollisionPolygon& p = d.polygons()[i];
            // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Raster im Test
            for (float y = std::floor(p.min_y / 32) * 32; y <= p.max_y; y += 32)
                // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Raster im Test
                for (float x = std::floor(p.min_x / 32) * 32; x <= p.max_x; x += 32) {
                    // Quadrat um 1 cm verkleinert: Berührung genau auf der Zellgrenze zählt nicht.
                    if (!polygon_hits_square(p, x + 0.01f, y + 0.01f, x + 31.99f, y + 31.99f)) continue;
                    const CollisionCell* c = d.find_cell(x + 16.0f, y + 16.0f);
                    if (!c || !listed[c - d.cells().data()][i]) ++incomplete;
                }
        }
    }
    check(files == 31, "Kollision in " + std::to_string(files) + " TRACKB-Dateien (Caliko06 assets.md: 31)");
    check(bad_count == 0, "Polygonzahl = Chunkgröße >> 5 (" + std::to_string(total) + " Polygone)");
    check(bad_box == 0, "Auswahlbyte liefert min/max der Ecken (" + std::to_string(bad_box) + " falsch)");
    check(bad_tri == 0, "Dreiecke: v3 == v2 (" + std::to_string(bad_tri) + " falsch)");
    check(bad_wall == 0, "Flag 2 ist senkrecht, |n.z| < 0.1 (" + std::to_string(bad_wall) + " falsch)");
    check(bad_full_wall == 0, "Flag 4 nur an Wänden von z -508 bis 508 (" + std::to_string(bad_full_wall) + " anders)");
    check(unreachable == 0, "Zellen über den Quadtree erreichbar (" + std::to_string(unreachable) + " nicht)");
    check(off_center == 0, "Zell-x/y ist die Mitte der 32-m-Zelle (" + std::to_string(off_center) + " anders)");
    check(incomplete == 0,
          "widx vollständig: Polygon in jeder Zelle, die es schneidet (" + std::to_string(incomplete) + " fehlen)");
}

NFSU_TEST_DATA(collision_ground_every_polygon) {
    // Jede Bodenfläche wird an ihrem eigenen Schwerpunkt gefunden: Zelle, Kantentest und Ebenenhöhe zusammen.
    // Gesucht wird knapp über der Fläche, gefunden werden muss sie selbst oder etwas Höheres darunter.
    size_t ground = 0, found = 0, exact = 0, slivers = 0;
    for (const char* id : kTracks) {
        const TrackCollision coll = TrackCollision::load(ChunkFile::load(trackb_path(game_dir, id)));
        const std::vector<CollisionPolygon>& polys = coll.data().polygons();
        for (size_t i = 1; i < polys.size(); ++i) {
            const CollisionPolygon& p = polys[i];
            if (!p.is_ground() || p.normal.z < 0.1f) continue;
            // Fläche in xy (Schnürsenkelformel). Ein Splitter mit v1 == v3 in xy (TRACKB1001 Polygon 9784, gleich in
            // 1103 und 1104) hat fast keine Fläche, sein Schwerpunkt liegt auf dem Rand.
            float area = 0;
            for (int k = 0; k < p.vertex_count; ++k) {
                const Vec3& a = p.v[k];
                const Vec3& b = p.v[(k + 1) % p.vertex_count];
                area += a.x * b.y - b.x * a.y;
            }
            if (std::fabs(area) * 0.5f < 0.05f) {
                ++slivers;
                continue;
            }
            Vec3 c{};
            for (int k = 0; k < p.vertex_count; ++k) c = c + p.v[k] * (1.0f / p.vertex_count);
            const float z = -((p.normal.x * c.x + p.normal.y * c.y) - p.plane_d) / p.normal.z;
            ++ground;
            SurfaceHit hit;
            if (coll.surface_at(c.x, c.y, z + 0.01f, hit) && hit.height >= z - 0.01f) {
                ++found;
                if (hit.polygon == i) ++exact;
            }
        }
    }
    check(ground > 100000 && found == ground, "Bodenpolygone am Schwerpunkt gefunden: " + std::to_string(found) +
                                                  " von " + std::to_string(ground) + " (davon genau dieses " +
                                                  std::to_string(exact) + ", ohne " + std::to_string(slivers) +
                                                  " Splitter unter 0.05 m²)");
}

NFSU_TEST_DATA(collision_route_ground) {
    // Routenknoten (0x34149, z = 0 in der Datei) gegen den Boden. Befund: Nicht jeder Knoten liegt auf Boden.
    // Die Route ist ein Catmull-Rom-Spline durch die Knoten (Basis Spline::InitBasis 0x59c850, erste Matrix
    // 0, -0.5, 1, -0.5 ...), läuft auf geteilten Straßen aber über den Mittelstreifen (TRACKB1001 Knoten 17..19
    // liegen hinter zwei einseitigen Wänden, Polygone 11106..11110 und 11773) und bei 1099 und 1202 auch außerhalb
    // aller Polygone. Geprüft wird darum:
    //   - Dragstrecken 1301..1308 (gerade, ohne Mittelstreifen): Boden unter jedem Knoten;
    //   - alle Strecken zusammen: Boden unter mindestens 85 % der Knoten (gemessen 89 %);
    //   - Höhen benachbarter Knoten mit Boden passen zusammen (Steigung).
    // Verkettet wie in der Fahrphysik: query() ab der Höhe des vorigen Knotens plus 4 m, sonst ohne Grenze
    // (ground_height_at wie 0x440ce0).
    size_t nodes = 0, grounded = 0, drag_nodes = 0, drag_grounded = 0, chained = 0, pairs = 0, steep = 0;
    float lo = 1e9f, hi = -1e9f;
    for (const char* id : kTracks) {
        const ChunkFile file = ChunkFile::load(trackb_path(game_dir, id));
        const TrackCollision coll = TrackCollision::load(file);
        const std::vector<Vec3> route = load_track_path(file);
        const bool drag = id[1] == '3';
        bool have_prev = false;
        Vec3 prev{};
        for (const Vec3& n : route) {
            ++nodes;
            if (drag) ++drag_nodes;
            float z = 0;
            GroundHit hit;
            if (have_prev && coll.query({n.x, n.y, prev.z + 4.0f}, hit)) {
                z = hit.height;
                ++chained;
            } else if (!coll.ground_height_at(n.x, n.y, z)) {
                have_prev = false;
                continue;
            }
            ++grounded;
            if (drag) ++drag_grounded;
            if (have_prev) {
                // Steigung zwischen Nachbarknoten unter 30 % plus 1 m Spiel.
                ++pairs;
                const float dxy = std::sqrt((n.x - prev.x) * (n.x - prev.x) + (n.y - prev.y) * (n.y - prev.y));
                if (std::fabs(z - prev.z) > 0.3f * dxy + 1.0f) {
                    ++steep;
                    std::printf("     Sprung: TRACKB%s (%.1f, %.1f) %.2f -> %.2f über %.1f m\n", id, n.x, n.y, prev.z,
                                z, dxy);
                }
            }
            lo = std::fmin(lo, z), hi = std::fmax(hi, z);
            prev = {n.x, n.y, z};
            have_prev = true;
        }
    }
    check(drag_nodes > 0 && drag_grounded == drag_nodes, "Dragstrecken: Boden unter " + std::to_string(drag_grounded) +
                                                             " von " + std::to_string(drag_nodes) + " Knoten");
    check(grounded * 100 >= nodes * 85,
          "alle Strecken: Boden unter " + std::to_string(grounded) + " von " + std::to_string(nodes) + " Routenknoten");
    check(steep * 100 <= pairs, "Nachbarknoten ohne Höhensprung: " + std::to_string(pairs - steep) + " von " +
                                    std::to_string(pairs) + " (verkettet über query: " + std::to_string(chained) + ")");
    check(lo > -130 && hi < 130, "Routenhöhen " + fmt("%.1f .. %.1f m", lo, hi) + " im Rahmen von 0x34134 (-127..127)");
}

NFSU_TEST_DATA(collision_walls_and_sweep) {
    const ChunkFile file = ChunkFile::load(trackb_path(game_dir, "1001"));
    const TrackCollision coll = TrackCollision::load(file);
    const std::vector<Vec3> route = load_track_path(file);
    size_t down_ok = 0, down_total = 0, walls_hit = 0, contact_ok = 0;
    for (size_t i = 0; i + 1 < route.size(); ++i) {
        float z = 0;
        if (!coll.ground_height_at(route[i].x, route[i].y, z)) continue;
        // Senkrechte Strecke nach unten trifft den Boden in derselben Höhe wie die 2D-Abfrage.
        ++down_total;
        SegmentHit down;
        const Vec3 above = {route[i].x, route[i].y, z + 5.0f};
        if (coll.sweep(above, {route[i].x, route[i].y, z - 5.0f}, polygon_kind::Ground, down) &&
            std::fabs(down.point.z - z) < 0.05f && down.normal.z > 0)
            ++down_ok;
        // Quer zur Route in 1 m Höhe: auf mindestens einer Seite steht innerhalb von 80 m eine Wand.
        const Vec3 dir = normalize(route[i + 1] - route[i]);
        const Vec3 side = {-dir.y, dir.x, 0};
        const Vec3 start = {route[i].x, route[i].y, z + 1.0f};
        SegmentHit wall;
        bool hit = coll.sweep(start, start + side * 80.0f, polygon_kind::Wall, wall);
        if (!hit) hit = coll.sweep(start, start + side * -80.0f, polygon_kind::Wall, wall);
        if (hit) {
            ++walls_hit;
            // Eine Kugel mit 1 m Radius knapp vor dem Treffpunkt berührt diese Wand, die Normale zeigt zurück.
            const Vec3 center = wall.point + wall.normal * 0.5f;
            std::vector<SphereContact> contacts;
            coll.sphere_contacts(center, 1.0f, polygon_kind::Wall, contacts);
            for (const SphereContact& c : contacts)
                if (c.polygon == wall.polygon && c.depth > 0.4f && dot(c.normal, wall.normal) > 0.9f) {
                    ++contact_ok;
                    break;
                }
        }
    }
    check(down_total > 80 && down_ok == down_total, "TRACKB1001: Strecke nach unten trifft Boden in Abfragehöhe (" +
                                                        std::to_string(down_ok) + " von " + std::to_string(down_total) +
                                                        ")");
    check(walls_hit * 10 >= down_total * 9, "TRACKB1001: Wand quer zur Route bei " + std::to_string(walls_hit) +
                                                " von " + std::to_string(down_total) + " Knoten");
    check(contact_ok == walls_hit, "TRACKB1001: Kugel vor der Wand berührt sie (" + std::to_string(contact_ok) +
                                       " von " + std::to_string(walls_hit) + ")");
}

NFSU_TEST_DATA(collision_wall_heights) {
    // Wände ohne Flag 4 (0x12) haben echte Höhen, ohne Streckung: Sie reichen unter den Boden und darüber hinaus
    // (TRACKB1001 bei (1337, -633): z 61.8..76.4, Boden davor 67.1). Prüfung: Der Boden 0.5 m vor oder hinter
    // der Wand liegt innerhalb ihrer z-Spanne. Gesucht wird bis zur Oberkante, damit Brücken darüber nicht zählen.
    size_t walls = 0, spans = 0;
    std::string per_track;
    for (const char* id : {"1001", "1102", "1201", "1304"}) {
        const TrackCollision coll = TrackCollision::load(ChunkFile::load(trackb_path(game_dir, id)));
        const size_t walls_before = walls, spans_before = spans;
        for (const CollisionPolygon& p : coll.data().polygons()) {
            if (!(p.flags & collision_flag::Wall) || (p.flags & collision_flag::ZTimes4)) continue;
            float foot = p.v[0].z, top = p.v[0].z;
            Vec3 mid{};
            for (int k = 0; k < p.vertex_count; ++k) {
                foot = std::fmin(foot, p.v[k].z), top = std::fmax(top, p.v[k].z);
                mid = mid + p.v[k] * (1.0f / p.vertex_count);
            }
            const Vec3 n = normalize({p.normal.x, p.normal.y, 0});
            bool ok = false;
            for (float s : {0.5f, -0.5f}) {
                SurfaceHit h;
                if (coll.surface_at(mid.x + n.x * s, mid.y + n.y * s, top, h) && h.height >= foot - 0.5f) ok = true;
            }
            ++walls;
            if (ok) ++spans;
        }
        per_track += std::string(" ") + id + ": " + std::to_string(spans - spans_before) + "/" +
                     std::to_string(walls - walls_before);
    }
    check(walls > 0 && spans * 10 >= walls * 9, "Boden innerhalb der Wandhöhe bei " + std::to_string(spans) + " von " +
                                                    std::to_string(walls) + " Wänden ohne Flag 4 (" + per_track + " )");
}

// Contact search of the car bodies (docs/module-dynamics/contacts.md "Contact search").
NFSU_TEST(collision_hull_overlap) {
    // A body of 4 x 2 x 1 m around the origin against the 1 m slab of a wall (0x473480).
    const ConvexHull car = ConvexHull::box({-2, -1, 0}, {2, 1, 1});
    const Vec3 up = {0, 0, 1};
    const auto wall = [](float x0, float y0, float x1, float y1, Vec3 n) {
        const Vec3 v[4] = {{x0, y0, -1}, {x1, y1, -1}, {x1, y1, 3}, {x0, y0, 3}};
        return ConvexHull::slab(v, 4, n, 1.0f);
    };
    HullPush push;
    check(hull_overlap(car, wall(1.7f, -5, 1.7f, 5, {-1, 0, 0}), up, push) && std::fabs(push.depth - 0.3f) < 1e-4f &&
              push.dir.x < -0.99f,
          "wall 0.3 m inside the front: push back 0.3 m");
    check(!hull_overlap(car, wall(2.01f, -5, 2.01f, 5, {-1, 0, 0}), up, push), "wall 1 cm ahead: apart");
    // From behind: the face is 1.5 m behind the front of the car's rear, the slab reaches back to x = -2.2.
    check(!hull_overlap(car, wall(-3.2f, -5, -3.2f, 5, {-1, 0, 0}), up, push), "behind the slab: apart");
    check(hull_overlap(car, wall(-2.8f, -5, -2.8f, 5, {-1, 0, 0}), up, push) && std::fabs(push.depth - 0.2f) < 1e-4f,
          "the back of the slab is solid too, 1 m behind the face");
    // The end of a wall pokes 0.25 m into the middle of the side, between the places of the former two spheres.
    check(hull_overlap(car, wall(0, 0.75f, 0, 6, {-1, 0, 0}), up, push) && std::fabs(push.depth - 0.25f) < 1e-4f &&
              push.dir.y < -0.99f,
          "wall end in the side: push sideways by 0.25 m, depth " + fmt("%.3f", push.depth));
    const std::vector<Vec3> cut = clip_to_hull({{0, 0.75f, -1}, {0, 6, -1}, {0, 6, 3}, {0, 0.75f, 3}}, car);
    Vec3 mid;
    for (const Vec3& p : cut) mid = mid + p * (1.0f / static_cast<float>(cut.size()));
    check(cut.size() == 4 && std::fabs(mid.x) < 1e-4f && std::fabs(mid.y - 0.875f) < 1e-4f &&
              std::fabs(mid.z - 0.5f) < 1e-4f,
          "the part of the wall face inside the car");
    // A body standing on the road above a wall of the level below does not touch it.
    const ConvexHull high = ConvexHull::box({-2, -1, 3.2f}, {2, 1, 4});
    check(!hull_overlap(high, wall(0, -5, 0, 5, {-1, 0, 0}), up, push), "wall top below the body: apart");
}

NFSU_TEST_DATA(collision_car_shapes) {
    // Every car has its hull in GEOMETRY.BIN (chunks 0x39200..0x39202, loader 0x472b00).
    std::vector<CarInfo> cars = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    size_t with = 0, whole = 0;
    for (CarInfo& c : cars) {
        load_car_hull(c, game_dir);
        if (!c.hull) continue;
        ++with;
        // A closed triangle mesh has 2n - 4 faces; a few cars have both diagonals of a flat quad, so more.
        if (c.hull->faces.size() >= 2 * c.hull->points.size() - 4) ++whole;
    }
    check(with == cars.size(), "a hull for " + std::to_string(with) + " of " + std::to_string(cars.size()) + " cars");
    check(whole == with, "hulls without a hole: " + std::to_string(whole));
    const ConvexHull& golf = *find_car_info(cars, "GOLF").hull;
    Vec3 lo = golf.points[0], hi = golf.points[0];
    for (const Vec3& p : golf.points) {
        lo = {std::fmin(lo.x, p.x), std::fmin(lo.y, p.y), std::fmin(lo.z, p.z)};
        hi = {std::fmax(hi.x, p.x), std::fmax(hi.y, p.y), std::fmax(hi.z, p.z)};
    }
    check(golf.points.size() == 41 && golf.faces.size() == 78, "GOLF: 41 points, 78 faces");
    check(std::fabs(lo.x + 2.167f) < 1e-3f && std::fabs(hi.x - 2.073f) < 1e-3f && std::fabs(lo.y + 0.885f) < 1e-3f &&
              std::fabs(hi.y - 0.887f) < 1e-3f && std::fabs(lo.z - 0.183f) < 1e-3f && std::fabs(hi.z - 1.269f) < 1e-3f,
          "GOLF: extents of the hull");

    // The end of a wall that pokes 0.25 m into the middle of the right side pushes the car 0.25 m to the left.
    const FlatGround flat(0);
    Vehicle v(find_car_info(cars, "GOLF"), flat);
    v.reset({0, 0, 0}, 0);
    const Vec3 at = v.position();
    const float y = at.y + lo.y + 0.25f;
    const float x = at.x - 0.3f;  // the face, the car's centre of mass in front of it
    const Vec3 end[4] = {{x, y - 5, -1}, {x, y, -1}, {x, y, 3}, {x, y - 5, 3}};
    Vehicle::WallContact hit;
    const bool touched = v.wall_contact(end, 4, {1, 0, 0}, hit);
    check(touched && std::fabs(hit.depth - 0.25f) < 0.02f && hit.normal.y > 0.99f,
          "wall end in the side of the GOLF: depth " + fmt("%.3f", hit.depth));
    // The same polygon seen from behind (0x467390) is no wall.
    const Vec3 back[4] = {end[1], end[0], end[3], end[2]};
    check(!v.wall_contact(back, 4, {-1, 0, 0}, hit), "back face of a wall: no contact");
}

namespace {

constexpr float kRoadZ = 40.0f;

// Height of a road that falls off to both sides of x = 0.
float road_height(float x, float slope) {
    return kRoadZ - std::fabs(x) * slope;
}

// 192 x 192 m in panels of 32 m.
TrackCollision built_road(float slope) {
    constexpr int kPanels = 6;
    constexpr float kPanel = 32.0f, kEdge = 96.0f;
    std::vector<nfsu::test::BuiltFace> faces;
    for (int column = 0; column < kPanels; ++column) {
        const float x = float(column) * kPanel - kEdge;
        const float near_z = road_height(x, slope), far_z = road_height(x + kPanel, slope);
        for (int row = 0; row < kPanels; ++row) {
            const float y = float(row) * kPanel - kEdge;
            faces.push_back({{Vec3{x, y, near_z},
                              {x + kPanel, y, far_z},
                              {x + kPanel, y + kPanel, far_z},
                              {x, y + kPanel, near_z}}});
        }
    }
    return nfsu::test::BuiltTrack(faces, {-kEdge, -kEdge, 0}, {kEdge, kEdge, kRoadZ}).collision();
}

struct Drop {
    const char* what = "";
    Vec3 forward, left;
    float height = 0;  // of the centre of mass above the road
    Vec3 velocity;     // m/s
    Mover mover = Mover::Full;
    float slope = 0;  // of the road to both sides of the car's middle
};

struct DropResult {
    float lowest = 1e9f;  // lowest point of the hull above the road, over all frames
    float hardest = 0;    // largest impulse
    float drift = 0;      // m the centre of mass moves in the last second
    float height = 0;     // of the lowest point at the end
    Vec3 up;              // at the end
};

// Lowest point of the hull above the road, the middle of the floor counts as well.
float hull_height(const Vehicle& v, const ConvexHull& hull, float slope) {
    constexpr float kFloor = 0.183f;  // of the GOLF, collision_car_shapes
    const auto height = [&](Vec3 p) {
        const Vec3 at = v.position() + v.forward() * p.x + v.left() * p.y + v.up() * p.z;
        return at.z - road_height(at.x, slope);
    };
    float lowest = height({0, 0, kFloor});
    for (const Vec3& p : hull.points) lowest = std::min(lowest, height(p));
    return lowest;
}

DropResult drop_car(const CarInfo& car, const Drop& drop) {
    const int frames = drop.slope > 0 ? 180 : 600;  // on a slope it rolls off the end of the road after that
    const TrackCollision road = built_road(drop.slope);
    Vehicle v(car, road);
    v.reset({0, 0, kRoadZ}, 0);
    v.set_mover(drop.mover);
    VehicleMotion motion;
    motion.position = {0, 0, kRoadZ + drop.height};
    motion.forward = drop.forward;
    motion.left = drop.left;
    motion.velocity = drop.velocity;
    v.set_motion(motion);
    std::vector<SphereContact> scratch;
    int contacts = 0;
    DropResult out;
    Vec3 rest;
    for (int i = 0; i < frames; ++i) {
        v.step({}, 1.0f / 60);
        resolve_track_contacts(road, v, scratch, contacts);
        out.lowest = std::min(out.lowest, hull_height(v, *car.hull, drop.slope));
        out.hardest = std::max(out.hardest, v.road_impulse());
        if (i < frames - 60) rest = v.center_of_mass();
        const Vec3 moved = v.center_of_mass() - rest;
        out.drift = std::max(out.drift, std::sqrt(dot(moved, moved)));
    }
    out.height = hull_height(v, *car.hull, drop.slope);
    out.up = v.up();
    return out;
}

CarInfo golf_with_hull(const std::string& game_dir) {
    CarInfo car = find_car_info(load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"))), "GOLF");
    load_car_hull(car, game_dir);
    return car;
}

std::string told(const Drop& drop, const DropResult& r) {
    return std::string(drop.what) + (drop.mover == Mover::Mellow ? ", simple physics" : "") + ": lowest " +
           fmt("%.3f m, at the end %.3f m, moves %.3f m", r.lowest, r.height, r.drift) +
           fmt(", up z %.2f, impulse %.1f", r.up.z, r.hardest);
}

}  // namespace

// The body of a car against the road (docs/module-dynamics/contacts.md "The body on the road").
NFSU_TEST(collision_road_touch) {
    const ConvexHull box = ConvexHull::box({-2, -1, -0.5f}, {2, 1, 0.5f});
    const TrackCollision road = built_road(0);
    const CollisionPolygon& panel = road.data().polygons()[0];
    const Vec3 over = {panel.v[0].x + 16, panel.v[0].y + 16, kRoadZ};
    PolygonSide side = PolygonSide::Unknown;
    const auto fall = [&](float from, float to) {
        const Vec3 speed = {0, 0, (to - from) * 60};
        BodyPath path;
        path.start = path.end = {over, {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, speed};
        path.start.position.z += from;
        path.end.position.z += to;
        path.duration = 1.0f / 60;
        return find_road_touch(box, path, panel, side);
    };
    check(!fall(0.9f, 0.51f), "1 cm above the road: no touch");
    const auto hit = fall(0.7f, 0.3f);
    check(hit && std::fabs(hit->back * 60 - 0.5f) < 0.02f && hit->normal.z > 0.99f && std::fabs(hit->push.z) < 1e-6f,
          "falls 0.4 m, touches half way: " + fmt("%.3f of the step before its end", hit ? hit->back * 60 : -1));
    const auto held = fall(-0.7f, -0.3f);
    check(held && held->normal.z > 0.99f, "touched from above before: the road still holds from above");
    side = PolygonSide::Unknown;
    const auto below = fall(-0.7f, -0.3f);
    check(below && below->normal.z < -0.99f, "from below the road holds from below");
    side = PolygonSide::Unknown;
    const auto stuck = fall(0.4f, 0.4f);
    check(stuck && stuck->push.z > 0.1f && stuck->push.z <= 0.15f, "0.1 m inside all the time: pushed out");
}

NFSU_TEST_DATA(collision_car_on_roof) {
    const CarInfo car = golf_with_hull(game_dir);
    for (const Mover mover : {Mover::Full, Mover::Mellow}) {
        const Drop drop{"dropped on the roof", {1, 0, 0}, {0, -1, 0}, 2.0f, {}, mover};
        const DropResult r = drop_car(car, drop);
        check(r.lowest > -0.05f && std::fabs(r.height) < 0.05f && r.drift < 0.05f && r.up.z < -0.9f, told(drop, r));
    }
}

NFSU_TEST_DATA(collision_car_on_side) {
    const CarInfo car = golf_with_hull(game_dir);
    for (const Mover mover : {Mover::Full, Mover::Mellow}) {
        for (const float side : {-1.0f, 1.0f}) {
            const Drop drop{side > 0 ? "dropped on the right side" : "dropped on the left side",
                            {1, 0, 0},
                            {0, 0, side},
                            2.0f,
                            {},
                            mover};
            const DropResult r = drop_car(car, drop);
            // It tips over onto its wheels.
            check(r.lowest > -0.05f && r.hardest > 1 && r.drift < 0.05f && r.up.z > 0.99f, told(drop, r));
        }
    }
}

NFSU_TEST_DATA(collision_car_floor) {
    const CarInfo car = golf_with_hull(game_dir);
    for (const Mover mover : {Mover::Full, Mover::Mellow}) {
        const Drop crest{"lands on a crest", {1, 0, 0}, {0, 1, 0}, 1.5f, {0, 0, -8}, mover, 0.3f};
        const DropResult c = drop_car(car, crest);
        check(c.lowest > -0.05f && c.hardest > 1, told(crest, c));
        const Drop nose{"lands on its nose", {0.94f, 0, -0.342f}, {0, 1, 0}, 2.0f, {20, 0, -10}, mover};
        const DropResult n = drop_car(car, nose);
        check(n.lowest > -0.05f && n.hardest > 1 && n.up.z > 0.99f, told(nose, n));
        // The bump stops of the springs hold a car that lands flat, however hard.
        const Drop flat{"lands flat", {1, 0, 0}, {0, 1, 0}, 1.5f, {20, 0, -12}, mover};
        const DropResult f = drop_car(car, flat);
        check(f.lowest > 0 && f.hardest == 0, told(flat, f));
    }
}
