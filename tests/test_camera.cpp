// Kamera (scene/camera_*, scene/chase_camera) gegen Werte aus Speed.exe: Tabellen und Konstanten aus dem
// Speicherabbild, Rechenwege aus dem Dekompilat. Siehe docs/module-camera.md.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"
#include "physics/car_info.h"
#include "physics/ground.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"
#include "scene/camera_cubic.h"
#include "scene/camera_cubic_mover.h"
#include "scene/camera_jump.h"
#include "scene/camera_math.h"
#include "scene/camera_shake.h"
#include "scene/camera_view.h"
#include "scene/chase_camera.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

std::string say(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

bool close_to(float a, float b, float eps) {
    return std::fabs(a - b) <= eps;
}
bool close3(Vec3 a, Vec3 b, float eps) {
    return close_to(a.x, b.x, eps) && close_to(a.y, b.y, eps) && close_to(a.z, b.z, eps);
}

const std::vector<CarInfo>& cars(const std::string& game_dir) {
    static std::vector<CarInfo> loaded;
    if (loaded.empty()) loaded = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    return loaded;
}

constexpr float kDt = 1.0f / 60.0f;

// Auto, das mit fester Geschwindigkeit längs +x fährt (alle Räder am Boden).
ChaseTarget cruising(float x, float speed) {
    ChaseTarget t;
    t.position = {x, 0, 0};
    t.velocity = {speed, 0, 0};
    t.speed = speed;
    t.surface = 1;  // ROAD
    return t;
}

}  // namespace

NFSU_TEST(camera_cubic_axis_steps) {
    // 0x593d40 mit +0x2e = 1: jedes Bild eine neue Hermite-Kurve vom jetzigen Wert und der jetzigen Steigung.
    CubicAxis a;
    a.duration = 1.0f;
    a.set_target(1.0f);
    check(a.state == CubicAxis::Retarget, "Ziel != Wert: Zustand 2 (0x4831c0)");
    a.step(0.1f);
    // a = -2, b = 3: x(0.1) = -0.002 + 0.03, Steigung (6 - 0.6) * 0.1.
    check(close_to(a.value, 0.028f, 1e-6f), say("Schritt 1: Wert %.6f (0.028)", a.value));
    check(close_to(a.rate, 0.54f, 1e-6f), say("Schritt 1: Steigung %.6f (0.54)", a.rate));
    a.step(0.1f);
    // Neu gelegt bei (0.028, 0.54): a = -1.404, b = 1.836 -> 0.098956.
    check(close_to(a.value, 0.098956f, 1e-5f), say("Schritt 2: Wert %.6f (0.098956)", a.value));
    check(a.state == CubicAxis::Retarget, "bleibt in Zustand 2");

    CubicAxis instant;  // Dauer 0 (Ansichten 2, 3): Ziel sofort
    instant.set_target(5.0f);
    instant.step(kDt);
    check(instant.value == 5.0f && instant.rate == 0.0f, "Dauer 0: Ziel im ersten Schritt");

    CubicAxis same;
    same.set_target(0.0f);
    check(same.state == CubicAxis::Idle, "Ziel gleich Wert: kein neues Legen");
}

NFSU_TEST(camera_pov_tuning_tables) {
    // tTable<CubicPovData> 0x705c70 bei 0.5: Mittel der Einträge 0x6fbf30 (Ansicht 0) usw.
    const CubicPovTuning distant = cubic_pov_tuning(0);
    check(distant.noise_gain == 150 && distant.eye_time == 1.0f && close_to(distant.target_time, 0.35f, 1e-6f) &&
              distant.fov_time == 0.75f,
          say("Ansicht 0 v0: %.2f %.3f %.3f %.3f (150, 1, 0.35, 0.75)", distant.noise_gain, distant.eye_time,
              distant.target_time, distant.fov_time));
    check(close3(distant.eye_accel_gain, {-0.15f, 0, 0}, 1e-6f), "Ansicht 0 v1: (-0.15, 0, 0)");
    check(
        close3(distant.eye_offset_min, {-1.5f, -1, -1}, 1e-6f) && close3(distant.eye_offset_max, {1.25f, 1, 1}, 1e-6f),
        "Ansicht 0 v2/v3: (-1.5, -1, -1) .. (1.25, 1, 1)");
    check(close3(distant.target_accel_gain, {-0.06f, 0, 0}, 1e-6f), "Ansicht 0 v4: (-0.06, 0, 0)");
    check(close3(distant.target_offset_min, {-1.25f, 0, -1}, 1e-6f) &&
              close3(distant.target_offset_max, {1.25f, 0, 1}, 1e-6f),
          "Ansicht 0 v5/v6");
    check(close3(distant.look_time, {0.3f, 0.3f, 0.55f}, 1e-6f), "Ansicht 0 v7: Blickzeiten (0.3, 0.3, 0.55)");
    const CubicPovTuning close = cubic_pov_tuning(1);
    check(close.noise_gain == 100 && close_to(close.eye_accel_gain.x, -0.125f, 1e-6f) &&
              close_to(close.eye_offset_max.x, 1.0f, 1e-6f) && close_to(close.look_time.z, 0.5f, 1e-6f),
          "Ansicht 1: 100, -0.125, max 1.0, Blick z 0.5");
    const CubicPovTuning hood = cubic_pov_tuning(2);
    check(hood.noise_gain == 50 && hood.eye_time == 0 && hood.target_time == 0 && hood.fov_time == 0.75f,
          "Ansicht 2: 50, Auge und Ziel sofort, Sichtfeld 0.75 s");
    check(cubic_pov_tuning(3).noise_gain == 40, "Ansicht 3: Rauschfaktor 40");
    check(cubic_pov_tuning(4).eye_time == distant.eye_time && cubic_pov_tuning(4).look_time.z == distant.look_time.z,
          "Ansicht 4 = Zahlen der Ansicht 0 (0x6fc030)");
}

NFSU_TEST(camera_average_and_curves) {
    Vec3Average avg;
    avg.record({4, 0, 0});
    check(avg.average().x == 4, "Mittel nach 1 Wert");
    avg.record({0, 0, 0});
    avg.record({0, 0, 0});
    avg.record({0, 0, 0});
    check(avg.average().x == 1, "Mittel über 4");
    avg.record({0, 0, 0});
    check(avg.average().x == 0, "ältester Wert fällt heraus");

    const camera::CurvePoint blend[2] = {{8, 0}, {13, 1}};  // 0x705b20
    check(camera::lookup_clamped(blend, 2, 5) == 0 && camera::lookup_clamped(blend, 2, 20) == 1, "Blickkurve geklemmt");
    check(close_to(camera::lookup_clamped(blend, 2, 10), 0.4f, 1e-6f), "Blickkurve bei 10 m/s: 0.4");

    check(close_to(jump_speed_threshold(0x80), 50.0f - 45.0f * 128.0f / 255.0f, 1e-4f),
          say("Sprung: Tempo-Schwelle bei Stufe 0x80 %.3f m/s", jump_speed_threshold(0x80)));
    check(close_to(jump_lookahead(0x80), 4.0f - 3.5f * 128.0f / 255.0f, 1e-4f), "Sprung: Vorschau 2.243 s");
    check(close_to(jump_min_height(0x80), 1.4961f, 1e-3f) && close_to(jump_min_time(0x80), 1.4961f, 1e-3f),
          "Sprung: Mindesthöhe und -zeit 1.496");

    check(camera::surface_noise(1, 12.3f, 45.6f) == 0, "Straße (1): kein Fahrbahnrauschen (Stärke 0)");
    float worst = 0;
    for (int i = 0; i < 200; ++i)
        worst = (std::max)(worst, std::fabs(camera::surface_noise(8, float(i) * 0.37f, float(i) * 0.11f)));
    check(worst > 0 && worst <= 0.5f * 0.05f + 1e-6f, say("Erde (8): Rauschen bis %.4f (höchstens 0.5 * 0.05)", worst));
    check(!camera::surface_blocks_camera(19) && camera::surface_blocks_camera(20) && !camera::surface_blocks_camera(28),
          "Glas und Autos übergeht die Wandprüfung, feste Wände nicht (0x6ef2dd)");
}

NFSU_TEST(camera_projection_angles) {
    // 0x40dd00 bei 640 x 480: waagrecht ftol(0x32dc * 1.1 / 2) = 7161, senkrecht ftol(0x32dc * 0.75 * 1.21 / 2) = 5907.
    const ProjectionAngles a = projection_angles(0x32dc, 640, 480);
    check(a.half_x == 7161 && a.half_y == 5907, say("Halbwinkel %d / %d (7161 / 5907)", a.half_x, a.half_y));
    const ProjectionAngles wide = projection_angles(0x32dc, 1280, 720);
    check(wide.half_x == 7161 && wide.half_y < a.half_y, "16:9: waagrecht gleich, senkrecht kleiner");
    const Mat4 p = game_projection(0x32dc, 640, 480, 0.5f, 10000.0f);
    check(close_to(p.m[0][0], 1.0f / std::tan(7161 * camera::kAngle16ToRad), 1e-5f), "m00 = 1 / tan(7161)");
    check(close_to(p.m[2][2], 10000.0f / 9999.5f, 1e-6f) && p.m[2][3] == 1.0f, "Tiefe wie D3D linkshändig");
}

NFSU_TEST_DATA(camera_chase_steady_state) {
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    const CameraRow* distant = rx7.camera_row(0);
    check(distant && close_to(distant->distance, -5.8f, 1e-4f) && close_to(distant->height, 1.7f, 1e-4f),
          "RX7 Zeile 0: -5.8 / 1.7");
    ChaseCamera cam(rx7);
    float x = 0;
    for (int i = 0; i < 600; ++i) {
        x += 20.0f * kDt;
        cam.update(cruising(x, 20.0f), kDt);
    }
    // Ohne Beschleunigung: Auge = Auto + Zeile, Blickpunkt in Zeilenhöhe über dem Auto (tan(0) = 0).
    check(close3(cam.eye(), {x - 5.8f, 0, 1.7f}, 1e-3f),
          say("Auge (%.3f, %.3f, %.3f), erwartet (%.3f, 0, 1.7)", cam.eye().x, cam.eye().y, cam.eye().z, x - 5.8f));
    check(close3(cam.look_target(), {x, 0, 1.7f}, 1e-3f), "Blickpunkt über dem Auto in 1.7 m");
    check(cam.fov16() == 0x32dc, "Sichtfeld 0x32dc (0x6fbdf4)");
    check(cam.camera_view().near_plane == 0.5f, "nahe Ebene 0.5");

    // Hohe Ansicht 4 (Neigung 3040): Blickpunkt bei -5.8 * tan(3040) + 3.45, gleitet über die Zeiten hin.
    cam.set_pov(4);
    for (int i = 0; i < 600; ++i) {
        x += 20.0f * kDt;
        cam.update(cruising(x, 20.0f), kDt);
    }
    const float tz = -5.8f * camera::tan16(3040) + 3.45f;
    check(close_to(cam.look_target().z, tz, 1e-3f), say("Ansicht 4: Blickhöhe %.3f (%.3f)", cam.look_target().z, tz));
    check(close_to(cam.eye().z, 3.45f, 1e-3f), "Ansicht 4: Augenhöhe 3.45");
}

// Der Fahrzeug-Ursprung liegt auf Fahrbahnhöhe, an diesen zwei Stellen auf 1102 knapp 1 cm darunter. Der Strahl zum
// Auge traf dort sofort die Straße, das Auge klappte für ein Bild senkrecht über das Auto (#3993).
NFSU_TEST_DATA(camera_chase_origin_under_road) {
    const TrackCollision road = TrackCollision::load(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1102.lzc")));
    for (const Vec3& at : {Vec3{2315.43f, -69.91f, 50.89f}, Vec3{2315.43f, -70.92f, 50.93f}}) {
        ChaseCamera cam(find_car_info(cars(game_dir), "GOLF"));
        cam.set_ground(&road);
        ChaseTarget car;
        car.position = at;
        car.forward = {0, -1, 0};
        car.left = {1, 0, 0};
        car.velocity = {0, -60, 0};
        cam.update(car, kDt);
        const float behind = std::hypot(cam.eye().x - at.x, cam.eye().y - at.y);
        check(behind > 4.0f, say("Auge %.2f m hinter dem Auto, %.2f m darüber", behind, cam.eye().z - at.z));
    }
}

// Die Sprungkamera steht an der Fahrbahn und wird überflogen, sie endet. Die Verfolgerkamera übernahm von dort und zog
// unter dem Auto durch, dort klappte der Mindestabstand das Auge für zwei Bilder senkrecht darüber (#3993).
NFSU_TEST_DATA(camera_jump_handover_below_car) {
    struct Flat final : GroundSource {
        bool query(const Vec3&, GroundHit& out) const override {
            out = GroundHit{0.0f, {0, 0, 1}, false};
            return true;
        }
    } flat;
    ChaseCamera cam(find_car_info(cars(game_dir), "GOLF"));
    cam.set_ground(&flat);
    for (int i = 0; i < 30; ++i) {  // Absprung
        const float t = static_cast<float>(i) * kDt;
        ChaseTarget car = cruising(40.0f * t, 40.0f);
        car.position.z = 0.5f + 12.0f * t - 4.9f * t * t;
        car.velocity.z = 12.0f - 9.8f * t;
        car.wheels_on_ground = 0;
        cam.update(car, kDt);
    }
    check(cam.special_mode() != 0, "Sprungkamera steht");
    check(!cam.inside_car(), "the jump camera shows the own car");
    const Vec3 stand = cam.eye();
    ChaseTarget car = cruising(stand.x, 40.0f);
    car.position = {stand.x, stand.y - 2.0f, stand.z + 7.0f};  // 7 m darüber
    car.wheels_on_ground = 0;
    int below = 0;
    for (int i = 0; i < 30; ++i, car.position.x += 40.0f * kDt) {
        cam.update(car, kDt);
        if (cam.eye().z < car.position.z - 0.5f) ++below;
    }
    check(cam.special_mode() == 0 && below == 0, say("nach der Sprungkamera %d Bilder unter dem Auto", below));
}

NFSU_TEST_DATA(camera_chase_acceleration_lag) {
    // Längsbeschleunigung 4 m/s²: Auge -0.15 * 4 = -0.6 m weiter hinten, Blickpunkt -0.06 * 4 = -0.24 m.
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    ChaseCamera cam(rx7);
    float x = 0, v = 15.0f;
    for (int i = 0; i < 900; ++i) {
        v += 4.0f * kDt;
        x += v * kDt;
        ChaseTarget t = cruising(x, v);
        t.acceleration = {4.0f, 0, 0};
        t.has_acceleration = true;
        cam.update(t, kDt);
    }
    check(close_to(cam.mover().eye_local().target().x, -6.4f, 1e-4f),
          say("Augenziel im Rahmen %.4f (-5.8 - 0.6)", cam.mover().eye_local().target().x));
    check(close_to(cam.mover().target_local().target().x, -0.24f, 1e-4f), "Blickpunktziel -0.24");
    // Stark bremsen: Versatz nach vorn höchstens 1.25 (v3).
    for (int i = 0; i < 120; ++i) {
        v -= 20.0f * kDt;
        x += v * kDt;
        ChaseTarget t = cruising(x, v);
        t.acceleration = {-20.0f, 0, 0};
        t.has_acceleration = true;
        cam.update(t, kDt);
    }
    check(close_to(cam.mover().eye_local().target().x, -5.8f + 1.25f, 1e-4f), "Bremsen: Versatz auf +1.25 geklemmt");
}

NFSU_TEST_DATA(camera_chase_crash_and_air) {
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    ChaseCamera cam(rx7);
    cam.set_jump_camera_level(0);  // Sprungkamera aus, hier zählt nur der Verfolger
    float x = 0;
    for (int i = 0; i < 300; ++i) {
        x += 20.0f * kDt;
        cam.update(cruising(x, 20.0f), kDt);
    }
    // Crash mit höchstens 2 Rädern: Zeile * 1.3 (0x6b6eb0), Augendauer / 1.3.
    ChaseTarget t = cruising(x, 20.0f);
    t.crashed = true;
    t.wheels_on_ground = 1;
    cam.update(t, kDt);
    check(close_to(cam.mover().eye_local().target().x, -5.8f * 1.3f, 1e-4f) &&
              close_to(cam.mover().eye_local().target().z, 1.7f * 1.3f, 1e-4f),
          "Crash: Augenziel * 1.3");
    check(close_to(cam.mover().eye_local().x.duration, 1.0f / 1.3f, 1e-6f), "Crash: Augendauer 1 / 1.3");

    // In der Luft: die Neigung der Blickrichtung fällt in 2 s auf 0 (Uhr seit dem letzten Bodenkontakt).
    ChaseCamera air(rx7);
    air.set_jump_camera_level(0);
    for (int i = 0; i < 60; ++i) air.update(cruising(float(i) * 0.3f, 18.0f), kDt);
    ChaseTarget up = cruising(18.0f, 18.0f);
    up.velocity = {18.0f, 0, 6.0f};
    up.wheels_on_ground = 0;
    for (int i = 0; i < 60; ++i) {
        up.position.x += 18.0f * kDt;
        air.update(up, kDt);
    }
    const float level = 1.0f - air.mover().airborne_seconds() / 2.0f;
    const float dz = 6.0f / std::sqrt(18.0f * 18.0f + 36.0f);
    check(close_to(air.mover().look_direction().target().z, dz * level, 1e-4f),
          say("Blickziel z %.4f nach %.2f s in der Luft (%.4f)", air.mover().look_direction().target().z,
              air.mover().airborne_seconds(), dz * level));
}

NFSU_TEST_DATA(camera_chase_smooth_fixed_step) {
    // Kein Ruckeln: Bei festem dt und gleichmäßiger Kurvenfahrt ändert sich die Augenbewegung je Bild nur wenig.
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    ChaseCamera cam(rx7);
    const float speed = 25.0f, radius = 60.0f;
    std::vector<Vec3> eyes;
    for (int i = 0; i < 900; ++i) {
        const float ang = speed / radius * kDt * static_cast<float>(i);
        ChaseTarget t;
        t.position = {radius * std::sin(ang), radius * (1 - std::cos(ang)), 0};
        t.forward = {std::cos(ang), std::sin(ang), 0};
        t.left = {-std::sin(ang), std::cos(ang), 0};
        t.velocity = t.forward * speed;
        t.speed = speed;
        t.surface = 1;
        cam.update(t, kDt);
        eyes.push_back(cam.eye());
    }
    float worst = 0;
    for (size_t i = 300; i + 1 < eyes.size(); ++i) {
        const Vec3 jerk = eyes[i + 1] - eyes[i] * 2.0f + eyes[i - 1];
        worst = (std::max)(worst, std::sqrt(dot(jerk, jerk)));
    }
    // Zentripetal: |a| dt² = 25²/60 / 3600 = 0.0029 m. Ruckeln wäre ein Vielfaches davon.
    check(worst < 0.004f, say("zweite Differenz des Auges höchstens %.5f m je Bild", worst));
    // Die Kamera zieht nach: Blick hinter der Fahrtrichtung zurück (Dauer 0.3 s), Auge außen in der Kurve.
    const ChaseTarget last = [&] {
        const float ang = speed / radius * kDt * 899.0f;
        ChaseTarget t;
        t.position = {radius * std::sin(ang), radius * (1 - std::cos(ang)), 0};
        t.forward = {std::cos(ang), std::sin(ang), 0};
        return t;
    }();
    const Vec3 rel = cam.eye() - last.position;
    const Vec3 left = {-last.forward.y, last.forward.x, 0};
    // Linkskurve: die Blickrichtung hängt nach rechts nach, das Auge (5.8 m dagegen) liegt also kurveninnen.
    check(dot(rel, left) > 0.05f, say("Auge %.3f m zur Kurveninnenseite (Nachziehen)", dot(rel, left)));
}

NFSU_TEST_DATA(camera_pov_cycle_and_look_back) {
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    ChaseCamera cam(rx7);
    std::vector<int> seen;
    for (int i = 0; i < 4; ++i) {
        cam.cycle_pov();
        seen.push_back(cam.pov());
    }
    check(seen == std::vector<int>({1, 2, 0, 1}), "Plätze 0, 1, 2, 4 ohne vierten Platz: 0 -> 1 -> 2 -> 0");
    cam.set_fourth_pov_slot(true);
    cam.set_pov(2);
    cam.cycle_pov();
    check(cam.pov() == 4, "mit viertem Platz: 2 -> 4");

    ChaseCamera back(rx7);
    for (int i = 0; i < 300; ++i) back.update(cruising(float(i) * 0.2f, 12.0f), kDt);
    back.set_look_back(true);
    back.update(cruising(300 * 0.2f, 12.0f), kDt);
    check(back.eye().x > 300 * 0.2f + 5.0f, say("Rückblick: Auge vor dem Auto (%.2f)", back.eye().x - 60.0f));
    check(back.look_target().x < back.eye().x, "Rückblick: Blick nach hinten");

    // Haube: fest am Auto, Ziel 1 m voraus und um tan(500) abgesenkt.
    ChaseCamera hood(rx7);
    hood.set_pov(2);
    ChaseTarget t = cruising(10, 10);
    hood.update(t, kDt);
    // The own car is left out exactly in the views inside it (0x48bcb0).
    for (int pov = 0; pov <= 4; ++pov) {
        ChaseCamera view(rx7);
        view.set_pov(pov);
        view.update(t, kDt);
        check(view.inside_car() == (pov == 2 || pov == 3), say("POV %d: inside the car %d", pov, view.inside_car()));
    }
    const CameraRow* row2 = rx7.camera_row(2);
    check(row2 && close_to(row2->distance, 0.716f, 1e-3f) && row2->aux == 500, "RX7 Zeile 2: +0.716 / Neigung 500");
    if (!row2) return;
    check(close3(hood.eye(), {10.0f + row2->distance, 0, row2->height}, 1e-4f),
          say("Haube: Auge (%.4f, %.4f, %.4f) fest am Auto", hood.eye().x, hood.eye().y, hood.eye().z));
    check(close_to(hood.camera_view().target.z, row2->height - camera::tan16(500), 1e-4f),
          "Haube: Blickpunkt 1 m voraus, gesenkt");
}

NFSU_TEST(camera_impact_shake) {
    ImpactShake s;
    s.on_acceleration({300, 0, 0}, false, false);  // 0.7 * 300 = 210 < 250
    check(!s.active(), "unter 250 kein Stoß");
    s.on_acceleration({400, 0, 0}, false, false);  // 280
    const float t = (280.0f - 250.0f) / 350.0f;
    check(s.active() && close_to(s.strength(), 0.08f + 0.08f * t, 1e-6f) &&
              close_to(s.duration(), 0.3f + 0.4f * t, 1e-6f),
          say("Stoß: Stärke %.5f, Dauer %.5f", s.strength(), s.duration()));
    check(s.envelope() == 1.0f, "Takt 0 gerade: voller Ausschlag");
    s.update(0.1f * s.duration());  // Zeit 0.1 -> k = ftol(1.7) = 1, ungerade
    check(s.envelope() == 0.0f, "Takt 1 ungerade: kein Ausschlag");
    // Hüllkurve 0x6f1390 bei 0.2: zwischen (0.1, 0.7) und (0.3, 0.5).
    const camera::CurvePoint env[5] = {{0, 1}, {0.1f, 0.7f}, {0.3f, 0.5f}, {0.5f, 0.4f}, {1, 0}};
    check(close_to(camera::lookup_zero_outside(env, 5, 0.2f), 0.6f, 1e-6f), "Hüllkurve bei 0.2: 0.6");
    // Ein schwächerer Stoß ersetzt einen stärkeren laufenden nicht.
    ImpactShake s3;
    s3.on_acceleration({0, 0, 300}, false, false);  // 2 * 300 = 600: Stärke 0.16
    const float strong = s3.strength();
    s3.on_acceleration({400, 0, 0}, false, false);
    check(s3.strength() == strong, "schwächerer Stoß überschreibt nicht");
    ImpactShake landing;
    landing.on_acceleration({0, 0, 300}, true, false);
    check(close_to(landing.strength(), 0.16f * 0.8f, 1e-6f) && close_to(landing.duration(), 0.7f * 1.2f, 1e-6f),
          "Landeansicht: Stärke * 0.8, Dauer * 1.2");
    ImpactShake pov3;
    pov3.on_acceleration({0, 0, 300}, false, true);
    check(!pov3.active(), "Ansicht 3: kein Stoß");
    // Zeitlupe: Ansicht unverändert.
    const Mat4 v = Mat4::look_at({0, 0, 0}, {1, 0, 0}, {0, 0, 1});
    const Mat4 shaken = landing.apply(v, 0.4f);
    check(shaken.m[0][0] == v.m[0][0] && shaken.m[1][2] == v.m[1][2], "Zeitfaktor 0.4: kein Stoß");
    int pitch = 0, yaw = 0;
    landing.angles(v, pitch, yaw);
    check(pitch != 0, say("Stoß nach oben dreht die Ansicht (Nicken %d)", pitch));
    // Ende nach der Hüllkurve (Zeit >= 1).
    for (int i = 0; i < 100; ++i) landing.update(kDt);
    check(!landing.active(), "Stoß endet nach seiner Dauer");
}

NFSU_TEST_DATA(camera_shake_presets_data) {
    const std::string path = path_join(game_dir, "Global/INGAMEB.BUN");
    const std::vector<CameraShakePreset> p = load_camera_shake_presets(ChunkFile::load(path));
    check(p.size() == 9, say("INGAMEB.BUN 0x34492: %u Datensätze (9)", unsigned(p.size())));
    if (p.size() != 9) return;
    const char* names[9] = {"ShakeA1", "ShakeA2", "ShakeA3", "ShakeA4", "ShakeB1",
                            "ShakeB2", "ShakeB3", "ShakeB4", "ShakeC2"};
    const int kinds[9] = {1, 1, 1, 1, 2, 2, 2, 2, 3};
    const size_t counts[9] = {26, 26, 26, 26, 10, 12, 10, 10, 32};
    bool ok = true;
    for (size_t i = 0; i < 9; ++i)
        ok = ok && p[i].name == names[i] && p[i].kind == kinds[i] && p[i].samples.size() == counts[i];
    check(ok, "Namen, Arten 1/2/3 und Probenzahlen 26..32");
    check(p[0].rate == 3.0f && p[4].rate == 4.0f && p[8].rate == 5.0f, "Rate 3, 4, 5");
    check(close_to(p[0].samples[0].x, 0.044f, 5e-4f) && close_to(p[0].samples[0].y, -0.078f, 5e-4f),
          say("ShakeA1 Probe 0: (%.4f, %.4f)", p[0].samples[0].x, p[0].samples[0].y));
}

NFSU_TEST_DATA(camera_jump_prediction_and_trigger) {
    // Flach mit Boden 0: Auto 3 m hoch, 30 m/s waagrecht. Vorschau 2.243 s, g = 9.8 (ohne Abtrieb).
    FlatGround ground(0);
    ChaseTarget car = cruising(0, 30.0f);
    car.position.z = 3.0f;
    car.wheels_on_ground = 0;
    car.mass = 1.0f;
    car.downforce = 0;
    for (auto& w : car.wheel_bottoms) w = {0, 0, 0};
    const FlightPrediction f = predict_flight(car, jump_lookahead(0x80), ground);
    const float fall = std::sqrt(2 * 3.0f / 9.8f);  // 0.782 s
    check(close_to(f.max_height, 3.0f, 1e-4f), say("größte Höhe %.3f (3.0)", f.max_height));
    check(f.flight_time <= fall && f.flight_time > fall - 0.2f,
          say("Flugzeit %.3f s (fällt nach %.3f s)", f.flight_time, fall));

    // Hoher, weiter Sprung bei 40 m/s: Sprungkamera startet, Zeitlupe 0.4, Ende beim ersten Bodenkontakt.
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    ChaseCamera cam(rx7);
    cam.set_ground(&ground);
    ChaseTarget j = cruising(0, 40.0f);
    j.velocity = {40.0f, 0, 8.0f};
    j.position.z = 4.0f;
    j.wheels_on_ground = 0;
    for (auto& w : j.wheel_bottoms) w = {0, 0, 0};
    int frames = 0;
    while (cam.special_mode() == 0 && frames < 16) {
        cam.update(j, kDt);
        ++frames;
    }
    check(cam.special_mode() == 6, say("Sprungkamera Modus %d nach %d Bildern", cam.special_mode(), frames));
    check(cam.time_scale() == 0.4f, "Zeitlupe 0.4");
    const float d = std::sqrt(dot(cam.eye() - j.position, cam.eye() - j.position));
    check(d > 30.0f, say("Standpunkt %.1f m vom Auto", d));
    j.wheels_on_ground = 1;
    cam.update(j, kDt);
    check(cam.special_mode() == 0 && cam.time_scale() == 1.0f, "Ende beim ersten Bodenkontakt, Zeit normal");
    ChaseCamera off(rx7);
    off.set_ground(&ground);
    off.set_jump_camera_level(0);
    j.wheels_on_ground = 0;
    for (int i = 0; i < 16; ++i) off.update(j, kDt);
    check(off.special_mode() == 0, "Stufe 0: keine Sprungkamera");
}

// Abbruch der Sprungkamera (#3993): senkrecht darüber oder im Bild verdeckt, kein Neustart im selben Sprung.
NFSU_TEST_DATA(camera_jump_abort) {
    FlatGround ground(0);
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    ChaseTarget j = cruising(0, 40.0f);
    j.velocity = {40.0f, 0, 8.0f};
    j.position.z = 4.0f;
    j.wheels_on_ground = 0;
    for (auto& w : j.wheel_bottoms) w = {0, 0, 0};
    const auto jumping = [&] {
        ChaseCamera cam(rx7);
        cam.set_ground(&ground);
        for (int i = 0; i < 16 && cam.special_mode() == 0; ++i) cam.update(j, kDt);
        return cam;
    };
    ChaseCamera steep = jumping();
    ChaseTarget above = j;
    above.position = steep.jump().view().eye + Vec3{0, 0, 30.0f};
    steep.update(above, kDt);
    check(steep.special_mode() == 0, "senkrecht darüber bricht die Sprungkamera ab");
    int running = 0;
    for (int i = 0; i < 40; ++i) steep.update(j, kDt), running += steep.special_mode() != 0;
    check(running == 0, say("kein Neustart im selben Sprung (%d Bilder an)", running));
    // drop_jump kommt aus dem Zeichnen: noch im selben Bild steht die Ansicht da, als hätte es die Sonderkamera nie
    // gegeben (sonst blitzt ein verdecktes Bild auf). Einmal beim Sprung, einmal bei der Crashkamera.
    for (const bool crash : {false, true}) {
        ChaseTarget car = j;
        if (crash) car.wheels_on_ground = 4;
        ChaseCamera roofed(rx7), plain(rx7);
        roofed.set_ground(&ground);
        plain.set_ground(&ground);
        plain.set_jump_camera_level(0);
        for (int i = 0; i < 16 && roofed.special_mode() == 0; ++i) {
            if (crash && i == 4) {
                roofed.notify_vehicle_impact(40.0f);
                plain.notify_vehicle_impact(40.0f);
            }
            roofed.update(car, kDt);
            plain.update(car, kDt);
        }
        check(roofed.special_mode() != 0, say("Sonderkamera läuft (Crash %d)", int(crash)));
        roofed.drop_jump();
        const Vec3 off_by = roofed.eye() - plain.eye();
        check(roofed.special_mode() == 0 && dot(off_by, off_by) < 1e-6f,
              say("verworfenes Bild zeigt die Verfolgerkamera (Crash %d, Abstand %.2f m)", int(crash),
                  std::sqrt(dot(off_by, off_by))));
    }
}

NFSU_TEST_DATA(camera_race_sim_1001) {
    // Echte Fahrt (Fahrphysik, Kollision, KI am Steuer) auf 1001: Wie oft springen Sonderkamera und Stoß an,
    // und wie ruhig bleibt das Auge relativ zum Auto?
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS"};
    RaceSimulation sim(game_dir, setup);
    const Vehicle& player = *sim.racer(0).vehicle;
    ChaseCamera cam(player.info());
    cam.set_ground(&sim.collision());
    cam.cut();
    ChaseCamera free_cam(player.info());  // ohne Kollision: zeigt, welcher Ruck von der Wandprüfung kommt
    free_cam.set_jump_camera_level(0);
    float worst_free = 0;
    int jerky_free = 0;
    Vec3 f_prev, f_prev2;
    const float dt = RaceSimulation::kStep;
    int jump_starts = 0, shake_starts = 0, frames = 0, air_frames = 0;
    // 1001 ist eben bis auf eine Kante bei (1416, -905): dort hebt das Auto ab (alle Räder in der Luft), und ob die
    // Vorschau für die Sprungkamera reicht, hängt am Tempo, also an der Fahrphysik.
    int jumps_elsewhere = 0;
    bool was_jump = false, was_shake = false;
    float worst_rel = 0;
    Vec3 rel_prev, rel_prev2;
    int since_cut = 0, jerky_frames = 0;
    for (double t = 0; t < 150.0 && sim.race().state() != RaceState::Finished; t += dt) {
        sim.update(dt);
        for (const RaceEvent& e : sim.take_events())
            if (e.type == RaceEventType::Reset && e.racer == 0) {
                cam.cut();
                free_cam.cut();
                since_cut = 0;
            }
        const ChaseTarget target = chase_target_of(player);
        cam.update(target, dt);
        free_cam.update(target, dt);
        ++frames;
        if (target.wheels_on_ground == 0) ++air_frames;
        const bool jump = cam.special_mode() != 0, shake = cam.shake().active();
        if (jump && !was_jump) {
            ++jump_starts;
            if (std::hypot(target.position.x - 1416.0f, target.position.y + 905.0f) > 60.0f) ++jumps_elsewhere;
            std::printf("     Sprungkamera bei t=%.1f s, (%.0f, %.0f, %.1f), %.0f km/h, Höhe %.2f, Flug %.2f s\n", t,
                        target.position.x, target.position.y, target.position.z, player.speed() * 3.6f,
                        cam.jump().last_prediction().max_height, cam.jump().last_prediction().flight_time);
        }
        if (shake && !was_shake) {
            ++shake_starts;
            std::printf("     Kamerastoß bei t=%.1f s, Stärke %.3f\n", t, cam.shake().strength());
        }
        was_jump = jump;
        was_shake = shake;
        const Vec3 rel = cam.eye() - target.position;
        if (++since_cut > 3 && !jump) {
            const Vec3 jerk = rel - rel_prev * 2.0f + rel_prev2;
            const float j = std::sqrt(dot(jerk, jerk));
            if (j > 0.05f) {
                ++jerky_frames;
                if (j > 0.3f) {
                    const Vec3 unclipped = cam.mover().view().eye;
                    std::printf(
                        "     Ruck %.3f m bei t=%.2f s, %.0f km/h, Räder %d, Auge (%.1f, %.1f, %.1f) rel (%.2f, %.2f, "
                        "%.2f)%s\n",
                        j, t, player.speed() * 3.6f, target.wheels_on_ground, unclipped.x, unclipped.y, unclipped.z,
                        rel.x, rel.y, rel.z, shake ? " Stoß" : "");
                }
            }
            worst_rel = (std::max)(worst_rel, j);
        }
        rel_prev2 = rel_prev;
        rel_prev = rel;
        const Vec3 frel = free_cam.eye() - target.position;
        if (since_cut > 3) {
            const Vec3 jerk = frel - f_prev * 2.0f + f_prev2;
            const float j = std::sqrt(dot(jerk, jerk));
            if (j > 0.05f) ++jerky_free;
            worst_free = (std::max)(worst_free, j);
        }
        f_prev2 = f_prev;
        f_prev = frel;
    }
    std::printf(
        "     1001: %d Bilder, %d ohne Bodenkontakt, %d Sprungkameras, %d Kamerastöße, Ruck Auge-Auto %.4f m, %d "
        "Bilder über 5 cm\n",
        frames, air_frames, jump_starts, shake_starts, worst_rel, jerky_frames);
    std::printf("     ohne Wandprüfung: Ruck %.4f m, %d Bilder über 5 cm\n", worst_free, jerky_free);
    check(jumps_elsewhere == 0 && jump_starts <= 1,
          say("1001: Sprungkamera nur an der Kante (%d, davon %d anderswo)", jump_starts, jumps_elsewhere));
}
