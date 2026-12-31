// Rollwinkel des Über-Autos (#3994): an der Abkürzung von Strecke 1005 fährt es nach Wandstoß und Rampenkante lange
// durch die Luft und lag dabei auf der Seite. Messwerte mit NFSU_ROLL_TRACE=1.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/race_simulation.h"
#include "game/racing_line.h"
#include "physics/car_info.h"
#include "physics/roll_watch.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"
#include "pilot_drive.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

struct RampRun {
    float roll = 0;   // größter Rollwinkel
    float climb = 0;  // erreichte Höhe über dem Start
};

// Auto folgt den Wegpunkten (Anfahrt, Rampe zwischen Mauern, Knick nach rechts) um offset Meter versetzt, mit
// Vollgas bis target (m/s).
RampRun drive_ramp(const TrackCollision& collision, const CarInfo& car, float target, float offset) {
    const Vec3 way[] = {{439, -574, 29}, {495, -569, 29}, {548, -549, 28}, {590, -510, 26},
                        {614, -455, 26}, {640, -397, 26}, {646, -367, 27}, {640, -300, 31},
                        {641, -218, 37}, {647, -150, 44}, {645, -60, 48},  {647, 0, 56},
                        {648, 40, 56},   {664, 63, 55},   {695, 80, 55},   {720, 106, 55}};
    Vehicle v(car, collision);
    v.reset({360, -576, 28}, 0);
    v.set_boost(test::kOverCar.power, test::kOverCar.grip);
    std::vector<SphereContact> scratch;
    int contacts = 0;
    size_t next = 0;
    RampRun out;
    const float start = v.position().z;
    for (int i = 0; i < 2400 && next < std::size(way); ++i) {
        Vec3 aim = way[next];
        if (aim.y > -20) aim.x += offset;
        Vec3 to = aim - v.position();
        to.z = 0;
        const float dist = std::sqrt(dot(to, to));
        if (dist < 14) {
            ++next;
            continue;
        }
        VehicleControls c;
        c.throttle = v.speed() < target ? 1.0f : 0.0f;
        c.steer = std::clamp(dot(to, v.left()) / dist * 4.0f, -1.0f, 1.0f);
        v.step(c, 1.0f / 60);
        resolve_track_contacts(collision, v, scratch, contacts);
        out.roll = (std::max)(out.roll, roll_degrees(v));
        out.climb = (std::max)(out.climb, v.position().z - start);
    }
    return out;
}

}  // namespace

NFSU_TEST_DATA(vehicle_ramp_roll) {
    const Fpu24 fpu;
    const std::vector<CarInfo> all = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const TrackCollision collision =
        TrackCollision::load(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1005.lzc")));
    const CarInfo& car = find_car_info(all, "GOLF");
    const bool trace = std::getenv("NFSU_ROLL_TRACE") != nullptr;
    for (const float target : {40.0f, 50.0f, 60.0f}) {
        for (const float offset : {-8.0f, -5.0f, -3.0f, 0.0f, 3.0f, 5.0f, 8.0f}) {
            const RampRun run = drive_ramp(collision, car, target, offset);
            if (trace)
                std::printf("     Ziel %2.0f Versatz %3.0f: Rolle %3.0f, Höhe %.1f\n", target, offset, run.roll,
                            run.climb);
            check(run.roll < 30, "Über-Auto bleibt auf den Rädern");
            check(run.climb > 25, "Über-Auto kommt die Rampe hinauf");
        }
    }
}
