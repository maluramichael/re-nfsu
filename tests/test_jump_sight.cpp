// Standpunkt der Sprungkamera (#3993): alle 50 m ein fliegendes Auto auf der Route, die Kamera muss es beim
// Auslösen sehen (keine Wand, keine Decke dazwischen).
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "game/route.h"
#include "physics/track_collision.h"
#include "scene/camera_jump.h"

using namespace nfsu;
using nfsu::test::check;

NFSU_TEST_DATA(camera_jump_sight) {
    for (const char* id : {"1001", "1005"}) {
        const ChunkFile trackb = ChunkFile::load(path_join(game_dir, std::string("Tracks/TRACKB") + id + ".lzc"));
        const TrackCollision collision = TrackCollision::load(trackb);
        const TrackData track = load_track_data(trackb);
        constexpr bool kReverse = false;
        const Route route(track, kReverse);
        int shots = 0, hidden = 0, skipped = 0, refused = 0;
        float z = 0;
        for (int i = 0; static_cast<float>(i) * 5.0f < route.length(); ++i) {
            const float d = static_cast<float>(i) * 5.0f;
            const RouteSample at = route.at(d);
            GroundHit ground;
            if (i == 0 && collision.ground_height_at(at.point.x, at.point.y, z)) continue;
            if (collision.query({at.point.x, at.point.y, z + 1.0f}, ground)) z = ground.height;
            if (i % 10 != 0) continue;
            ChaseTarget car;
            car.position = {at.point.x, at.point.y, z + 2.0f};
            car.forward = at.tangent;
            car.velocity = at.tangent * 50.0f;
            JumpCamera camera;
            camera.set_road(
                [&](Vec3 from, float meters, RoadPoint& road) { return road_ahead(route, from, meters, road); });
            SegmentHit hit;
            // Die linear verbundenen Routenknoten führen stellenweise durch eine Wand: kein Platz für ein Auto.
            const Vec3 eye_height = car.position + Vec3{0, 0, 1};
            std::vector<SphereContact> contacts;
            if (collision.sphere_contacts(eye_height, 2.5f, polygon_kind::Solid, contacts) ||
                collision.sweep(eye_height, eye_height + car.forward * 8.0f, polygon_kind::Solid, hit) ||
                collision.sweep(eye_height, eye_height - car.forward * 8.0f, polygon_kind::Solid, hit)) {
                ++skipped;
                continue;
            }
            if (!camera.on_vehicle_impact(50.0f, car, &collision, &collision)) {
                ++refused;
                continue;
            }
            ++shots;
            if (collision.sweep(eye_height, camera.view().eye, polygon_kind::Solid, hit)) ++hidden;
        }
        std::printf("     %s: %d Standpunkte, %d verdeckt, %d Stellen ohne Platz, %d ohne Kamera\n", id, shots, hidden,
                    skipped, refused);
        check(shots > 20 && hidden == 0, "Sprungkamera sieht das Auto");
        check(refused * 8 <= shots, "Sprungkamera fällt höchstens an jeder neunten Stelle aus");
    }
}
