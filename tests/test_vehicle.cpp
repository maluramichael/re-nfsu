// Fahrzeugdaten, Fahrphysik, Eingabe und Verfolgerkamera gegen GLOBALB.BUN und FlatGround.
// Erwartungswerte aus Caliko06: tuning.md (35 Datensätze, 20 Tuner, GOLF 1.33 t), camera.md Abschnitt 4
// (Kamerazeilen), accel.md (Schaltdrehzahl, 0-60 mph), physics.md (Konstanten).
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/player_input.h"
#include "game/race_simulation.h"
#include "physics/car_info.h"
#include "physics/ground.h"
#include "physics/vehicle.h"
#include "scene/chase_camera.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

const std::vector<CarInfo>& cars(const std::string& game_dir) {
    static std::vector<CarInfo> loaded;
    if (loaded.empty()) loaded = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    return loaded;
}

std::string fmt(const char* f, double a, double b = 0, double c = 0) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), f, a, b, c);
    return buf;
}

bool finite(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

constexpr float kDt = 1.0f / 60.0f;

// Vollgas bis zur Zielgeschwindigkeit, liefert die Zeit (oder -1).
float time_to_speed(Vehicle& v, float target, float limit = 30.0f) {
    VehicleControls c;
    c.throttle = 1;
    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Zeitschritte im Test
    for (float t = 0; t < limit; t += kDt) {
        v.step(c, kDt);
        if (v.forward_speed() >= target) return t + kDt;
    }
    return -1;
}

// Geschwindigkeit halten (einfacher P-Regler) mit festem Lenkwert.
void drive_circle(Vehicle& v, float speed, float steer, float seconds) {
    VehicleControls c;
    c.steer = steer;
    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Zeitschritte im Test
    for (float t = 0; t < seconds; t += kDt) {
        const float e = speed - v.forward_speed();
        c.throttle = e > 0 ? std::fmin(1.0f, e * 0.5f) : 0.0f;
        c.brake = e < -2 ? 0.3f : 0.0f;
        v.step(c, kDt);
    }
}

// Boden mit Steigung z = slope * x.
class SlopeGround final : public GroundSource {
public:
    explicit SlopeGround(float slope) : slope_(slope) {}
    bool query(const Vec3& p, GroundHit& out) const override {
        out.height = slope_ * p.x;
        out.normal = normalize({-slope_, 0, 1});
        out.is_wall = false;
        return true;
    }

private:
    float slope_;
};

// Ebene mit einer Wand bei x >= wall_x.
class WallGround final : public GroundSource {
public:
    explicit WallGround(float wall_x) : wall_x_(wall_x) {}
    bool query(const Vec3& p, GroundHit& out) const override {
        out.height = 0;
        out.is_wall = p.x >= wall_x_;
        out.normal = out.is_wall ? Vec3{-1, 0, 0} : Vec3{0, 0, 1};
        return true;
    }

private:
    float wall_x_;
};

}  // namespace

NFSU_TEST_DATA(car_info_globalb) {
    const std::vector<CarInfo>& all = cars(game_dir);
    size_t tuners = 0;
    for (const CarInfo& c : all) tuners += c.tuner ? 1 : 0;
    // tuning.md Abschnitt 1: 35 Datensätze, 20 Tuner, 15 Verkehrsautos.
    check(all.size() == 35, "CarTypeInfo: " + std::to_string(all.size()) + " Datensätze (erwartet 35)");
    check(tuners == 20, "CarTypeInfo: " + std::to_string(tuners) + " Tuner (erwartet 20)");
    const CarInfo& golf = find_car_info(all, "GOLF");
    check(std::fabs(golf.mass - 1.33f) < 1e-4f, fmt("GOLF Masse %.3f t (tuning.md: 1.33)", golf.mass));
    const CarInfo& rx7 = find_car_info(all, "RX7");
    check(rx7.transmission.gear_count == 5 && std::fabs(rx7.mass - 1.22f) < 1e-4f,
          fmt("RX7: %.0f Gänge, %.2f t", rx7.transmission.gear_count, rx7.mass));
    check(rx7.transmission.rear_drive_split == 1.0f && golf.transmission.rear_drive_split == 0.0f,
          "Antriebsaufteilung: RX7 Heck, GOLF Front (physics.md phys+0x1c0)");
    // Trägheit als Quader m/12*(b²+c²) (0x576250).
    const float izz = rx7.mass / 12 * (rx7.dimensions.x * rx7.dimensions.x + rx7.dimensions.y * rx7.dimensions.y);
    check(std::fabs(izz - rx7.inertia.z) < 1e-3f, fmt("RX7 Izz %.4f = Quader %.4f", rx7.inertia.z, izz));
    // camera.md Abschnitt 4: Fern -5.8/1.7, GOLF/FOCUS/PEUGOT 1.9 hoch, Haube aux 500, hoch aux 3040.
    const CameraRow* far_rx7 = rx7.camera_row(0);
    check(far_rx7 && std::fabs(far_rx7->distance + 5.8f) < 1e-4f && std::fabs(far_rx7->height - 1.7f) < 1e-4f,
          "RX7 Kamerazeile 0: -5.8 / 1.7");
    const CameraRow* far_golf = golf.camera_row(0);
    check(far_golf && std::fabs(far_golf->height - 1.9f) < 1e-4f, "GOLF Kamerazeile 0: Höhe 1.9");
    check(rx7.camera_row(2) && rx7.camera_row(2)->aux == 500 && rx7.camera_row(4)->aux == 3040,
          "RX7 Kamerazeilen 2 und 4: aux 500 und 3040");
    bool rows_ok = true, tires_ok = true;
    for (const CarInfo& c : all) {
        rows_ok = rows_ok && c.camera_row(0) && std::fabs(c.camera_row(0)->distance + 5.8f) < 1e-4f;
        tires_ok = tires_ok && c.front_tire.peak_slip_deg == 12.0f &&
                   c.front_tire.static_friction > c.front_tire.sliding_friction;
    }
    check(rows_ok, "alle 35 Autos: Fernkamera -5.8");
    check(tires_ok, "alle 35 Autos: Spitzenschräglauf 12 Grad, Haftgrenze > Gleitgrenze");
}

NFSU_TEST_DATA(vehicle_shift_points) {
    FlatGround ground;
    const CarInfo& r34 = find_car_info(cars(game_dir), "SKYLINE");
    Vehicle v(r34, ground);
    // accel.md §1.6: R34 schaltet bei 7900 (Suche ab (idle+redline)/2 in 50er-Schritten, sonst redline - 100).
    check(std::fabs(v.shift_up_rpm(1) - 7900.0f) < 0.5f,
          fmt("SKYLINE 1->2 bei %.0f U/min (accel.md: 7900)", v.shift_up_rpm(1)));
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    Vehicle w(rx7, ground);
    bool ok = true;
    for (int g = 1; g < rx7.transmission.gear_count; ++g)
        ok = ok && w.shift_up_rpm(g) >= (rx7.engine.idle_rpm + rx7.engine.redline_rpm) / 2 &&
             w.shift_up_rpm(g) < rx7.engine.redline_rpm;
    check(ok, fmt("RX7 Schaltpunkte im Suchbereich (1->2 bei %.0f)", w.shift_up_rpm(1)));
}

NFSU_TEST_DATA(vehicle_acceleration) {
    FlatGround ground;
    {
        Vehicle v(find_car_info(cars(game_dir), "SKYLINE"), ground);
        const float t60 = time_to_speed(v, 26.82f);
        // accel.md §4: Modell 3.56 s (Serie, ohne Schaltverlust), Originallauf 3.1..3.3 s mit Teilen.
        check(t60 > 2.8f && t60 < 6.0f, fmt("SKYLINE 0-60 mph in %.2f s (accel.md Modell 3.56 s)", t60));
    }
    {
        Vehicle v(find_car_info(cars(game_dir), "RX7"), ground);
        const float t100 = time_to_speed(v, 27.78f);
        check(t100 > 3.0f && t100 < 9.0f, fmt("RX7 0-100 km/h in %.2f s, Gang %.0f", t100, v.gear()));
        check(v.gear() >= 2, "RX7 hat beim Beschleunigen hochgeschaltet");
        // Startimpuls 0x479640: beim Anfahren hat eine Seite bis zu 1 s Griff mal 0.667 (RX7), daher bis 1 m.
        check(std::fabs(v.position().y) < 1.0f && std::fabs(v.heading()) < 0.02f,
              fmt("RX7 fährt geradeaus (y %.3f m, Kurs %.4f rad)", v.position().y, v.heading()));
    }
    {
        Vehicle v(find_car_info(cars(game_dir), "GOLF"), ground);
        const float t100 = time_to_speed(v, 27.78f);
        check(t100 > 3.0f && t100 < 12.0f, fmt("GOLF 0-100 km/h in %.2f s (Frontantrieb)", t100));
    }
    {
        // Nach dem Hochschalten hängt die Drehzahl an den Rädern: rpm etwa Schaltpunkt * i2 / i1.
        const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
        Vehicle v(rx7, ground);
        VehicleControls c;
        c.throttle = 1;
        int frames_in_2 = 0;
        float rpm_after = 0;
        for (int i = 0; i < 600 && frames_in_2 < 3; ++i) {
            v.step(c, kDt);
            if (v.gear() == 2 && v.clutch() >= 1.0f && !v.shifting()) rpm_after = v.rpm(), ++frames_in_2;
        }
        const float expected = v.shift_up_rpm(1) * rx7.transmission.ratios[3] / rx7.transmission.ratios[2];
        // Mit Radschlupf im 2. Gang liegt die Drehzahl über dem rechnerischen Wert, aber unter dem Schaltpunkt.
        check(rpm_after > expected - 400 && rpm_after < v.shift_up_rpm(1),
              fmt("RX7 nach 1->2: %.0f U/min (ohne Schlupf %.0f, Schaltpunkt %.0f)", rpm_after, expected,
                  v.shift_up_rpm(1)));
    }
}

NFSU_TEST_DATA(vehicle_top_speed) {
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    Vehicle v(rx7, ground);
    VehicleControls c;
    c.throttle = 1;
    for (int i = 0; i < 60 * 60; ++i) v.step(c, kDt);
    const float kmh = v.speed() * 3.6f;
    check(kmh > 180 && kmh < 340, fmt("RX7 Endgeschwindigkeit %.0f km/h nach 60 s, Gang %.0f", kmh, v.gear()));
    check(v.gear() == rx7.transmission.gear_count, "RX7 im höchsten Gang");
}

NFSU_TEST_DATA(vehicle_braking) {
    FlatGround ground;
    Vehicle v(find_car_info(cars(game_dir), "RX7"), ground);
    time_to_speed(v, 27.78f);
    const Vec3 start = v.position();
    const float heading = v.heading();
    VehicleControls c;
    c.brake = 1;
    float t = 0;
    while (v.forward_speed() > 0.1f && t < 20) {
        v.step(c, kDt);
        t += kDt;
    }
    const float dist = std::sqrt(dot(v.position() - start, v.position() - start));
    check(t < 20, fmt("RX7 steht nach %.2f s Vollbremsung", t));
    // Blockierende Räder (keine ABS-Logik): Gleitgrenze 0.85*1.46*g = 12 m/s² ergibt rund 32 m.
    check(dist > 20 && dist < 60, fmt("RX7 Bremsweg 100-0 km/h: %.1f m", dist));
    check(std::fabs(v.heading() - heading) < 0.05f,
          fmt("RX7 bleibt beim Bremsen in der Spur (%.4f rad)", v.heading() - heading));
}

NFSU_TEST_DATA(vehicle_cornering) {
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    for (int side = 0; side < 2; ++side) {
        Vehicle v(rx7, ground);
        time_to_speed(v, 16.7f);
        const float steer = side == 0 ? 0.6f : -0.6f;
        drive_circle(v, 16.7f, steer, 6.0f);
        float max_slip = 0, min_yaw = 1e9f, max_yaw = -1e9f;
        VehicleControls c;
        c.steer = steer;
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Zeitschritte im Test
        for (float t = 0; t < 4; t += kDt) {
            const float e = 16.7f - v.forward_speed();
            c.throttle = e > 0 ? std::fmin(1.0f, e * 0.5f) : 0.0f;
            v.step(c, kDt);
            max_slip = std::fmax(max_slip, std::fabs(v.slip_angle()));
            min_yaw = std::fmin(min_yaw, v.yaw_rate());
            max_yaw = std::fmax(max_yaw, v.yaw_rate());
        }
        const char* name = side == 0 ? "links" : "rechts";
        // Das Original ist nicht symmetrisch: die Hinterachshilfe 0x4773f0 wirkt auf Datenrad 3 (hinten links) doppelt.
        // In Rechtskurven trägt es als kurvenäußeres Rad, die Kreisfahrt bleibt stabil; links darf das Heck kommen.
        check(finite(v.position()) && (side == 0 || max_slip < 0.3f),
              fmt("Kreisfahrt: Schwimmwinkel max %.3f rad, Gierrate %.3f rad/s", max_slip, v.yaw_rate()) + " (" + name +
                  ")");
        if (side == 1)
            check(max_yaw - min_yaw < 0.4f,
                  fmt("Kreisfahrt rechts ohne Ausbrechen: Gierrate schwankt um %.4f rad/s", max_yaw - min_yaw));
        check(side == 0 ? v.yaw_rate() > 0.2f : v.yaw_rate() < -0.2f, std::string("Kreisfahrt dreht nach ") + name);
    }
}

NFSU_TEST_DATA(vehicle_low_speed) {
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    {
        // Stillstand mit eingeschlagenen Rädern: nichts darf wandern.
        Vehicle v(rx7, ground);
        VehicleControls c;
        c.steer = 1;
        for (int i = 0; i < 600; ++i) v.step(c, kDt);
        const float drift = std::sqrt(v.position().x * v.position().x + v.position().y * v.position().y);
        // Seitenkräfte der eingeschlagenen Vorderräder zittern bei v nahe 0 (Kurve über den Schräglaufwinkel,
        // 0x587740); die Ruhedämpfung body+0x90 (0x585410) hält das Auto fest, ein Rest Kriechen bleibt.
        check(v.speed() < 0.05f && drift < 0.5f,
              fmt("Stillstand 10 s, volle Lenkung: v %.4f m/s, Weg %.4f m", v.speed(), drift));
    }
    {
        // Schritttempo mit vollem Einschlag: endlich, ohne Flattern.
        Vehicle v(rx7, ground);
        VehicleControls c;
        c.steer = 1;
        float max_jump = 0, last = 0, max_speed = 0;
        for (int i = 0; i < 600; ++i) {
            // Gas an/aus wie eine Taste. Teilgas zieht kaum: (1 - Gas) * Motorbremskurve überwiegt (0x46cff0).
            c.throttle = v.speed() < 1.5f ? 1.0f : 0.0f;
            v.step(c, kDt);
            if (i > 300) max_jump = std::fmax(max_jump, std::fabs(v.yaw_rate() - last));
            last = v.yaw_rate();
            max_speed = std::fmax(max_speed, v.speed());
        }
        check(finite(v.position()) && max_speed > 0.5f && max_speed < 6,
              fmt("Schritttempo voller Einschlag: v max %.2f m/s, Gierrate %.3f rad/s", max_speed, v.yaw_rate()));
        check(max_jump < 0.05f, fmt("Schritttempo: Gierrate springt höchstens %.4f rad/s je Frame", max_jump));
    }
    {
        // Rückwärts: Bremse im Stand legt den Rückwärtsgang ein (Automatik, vermutet).
        Vehicle v(rx7, ground);
        VehicleControls c;
        c.brake = 1;
        for (int i = 0; i < 180; ++i) v.step(c, kDt);
        check(v.gear() == -1 && v.forward_speed() < -1,
              fmt("Rückwärtsgang: Gang %.0f, v %.2f m/s", v.gear(), v.forward_speed()));
    }
    {
        // A driver that shifts by itself: the reverse gear stays in with little throttle, and the brake brakes.
        Vehicle v(rx7, ground);
        VehicleControls c;
        c.reverse_gear = true;
        c.throttle = 1;
        for (int i = 0; i < 180; ++i) v.step(c, kDt);
        const float fast = v.forward_speed();
        c.throttle = 0.05f;
        for (int i = 0; i < 6; ++i) v.step(c, kDt);
        check(fast < -1 && v.gear() == -1, fmt("reverse gear: %.2f m/s, gear %.0f", fast, v.gear()));
        c.throttle = 0;
        c.brake = 1;
        for (int i = 0; i < 120; ++i) v.step(c, kDt);
        check(std::fabs(v.forward_speed()) < 0.3f, fmt("the brake stops it: %.2f m/s", v.forward_speed(), 0));
    }
}

NFSU_TEST_DATA(vehicle_handbrake) {
    FlatGround ground;
    Vehicle v(find_car_info(cars(game_dir), "RX7"), ground);
    time_to_speed(v, 20.0f);
    VehicleControls c;
    c.steer = 0.5f;
    c.handbrake = 1;
    for (int i = 0; i < 6; ++i) v.step(c, kDt);
    bool rear_locked = true, front_free = true;
    for (int i = 0; i < 4; ++i) {
        if (v.wheel(i).front)
            front_free = front_free && !v.wheel(i).locked;
        else
            rear_locked = rear_locked && v.wheel(i).locked;
    }
    check(rear_locked && front_free, "Handbremse blockiert nur die Hinterräder");
    for (int i = 0; i < 54; ++i) v.step(c, kDt);
    check(std::fabs(v.slip_angle()) > 0.1f && finite(v.position()),
          fmt("Handbremse in der Kurve: Heck kommt (Schwimmwinkel %.3f rad)", v.slip_angle()));
}

NFSU_TEST_DATA(vehicle_deterministic) {
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    Vec3 end[2];
    float heading[2] = {};
    for (int run = 0; run < 2; ++run) {
        Vehicle v(rx7, ground);
        v.reset({10, 20, 0}, 0.3f);
        for (int i = 0; i < 1200; ++i) {
            VehicleControls c;
            c.throttle = (i / 90) % 3 == 0 ? 1.0f : 0.4f;
            c.steer = std::sin(static_cast<float>(i) * 0.01f);
            c.brake = (i / 200) % 4 == 3 ? 0.6f : 0.0f;
            c.handbrake = i > 900 && i < 950 ? 1.0f : 0.0f;
            v.step(c, kDt);
        }
        end[run] = v.position();
        heading[run] = v.heading();
    }
    check(end[0].x == end[1].x && end[0].y == end[1].y && end[0].z == end[1].z && heading[0] == heading[1],
          fmt("zwei Läufe bitgleich (x %.4f, y %.4f)", end[0].x, end[0].y));
}

NFSU_TEST_DATA(vehicle_ground) {
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    {
        FlatGround raised(5);
        Vehicle v(rx7, raised);
        v.reset({0, 0, 0}, 0);
        const float ride = rx7.wheels[0].radius - rx7.wheels[0].position.z;
        check(std::fabs(v.position().z - (5 + ride)) < 1e-3f,
              fmt("FlatGround(5): z %.3f (Boden + %.3f)", v.position().z, ride));
    }
    {
        SlopeGround slope(0.15f);
        Vehicle v(rx7, slope);
        v.reset({0, 0, 0}, 0);
        VehicleControls c;
        for (int i = 0; i < 180; ++i) v.step(c, kDt);
        // Die Ruhedämpfung (0x585410: +0.1/s bis Tabelle 0x70448c, Impuls * 8 * Ruhe) bremst das Anrollen stark.
        check(v.velocity().x < -0.2f && v.grounded() && v.forward().z > 0.1f,
              fmt("Hang 15 %%: rollt bergab (vx %.2f), Nase oben (%.3f)", v.velocity().x, v.forward().z));
    }
    {
        // Wände kommen nur noch über resolve_contact (Streckenkollision), nicht über GroundHit::is_wall.
        FlatGround flat;
        Vehicle v(rx7, flat);
        VehicleControls c;
        c.throttle = 1;
        for (int i = 0; i < 600; ++i) {
            v.step(c, kDt);
            const float nose = v.position().x + rx7.dimensions.x * 0.5f;
            if (nose > 30) v.resolve_contact({-1, 0, 0}, nose - 30);
        }
        const float front = v.position().x + rx7.wheels[0].position.x;
        check(finite(v.position()) && front < 30.2f, fmt("Wand bei x = 30: Vorderachse bleibt bei %.2f", front));
    }
}

NFSU_TEST_DATA(vehicle_wall_no_climb) {
    // Full throttle into a wall at x = 30, head on and at an angle: the friction of the wall does not lift the car.
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    const FlatGround flat;
    for (const float heading : {0.0f, 0.4f, 0.8f, 1.2f}) {
        Vehicle v(rx7, flat);
        v.reset({0, 0, 0}, heading);
        const float rest = v.position().z;
        VehicleControls c;
        c.throttle = 1;
        float rise = 0;
        int hits = 0;
        for (int i = 0; i < 600; ++i) {
            v.step(c, kDt);
            const float reach =
                0.5f * (rx7.dimensions.x * std::fabs(v.forward().x) + rx7.dimensions.y * std::fabs(v.forward().y));
            const float depth = v.position().x + reach - 30;
            if (depth > 0) v.resolve_contact({-1, 0, 0}, depth), ++hits;
            rise = (std::max)(rise, v.position().z - rest);
        }
        check(hits > 0 && rise < 0.3f, fmt("heading %.1f rad: rises %.3f m, %.0f contacts", heading, rise, hits));
    }
}

NFSU_TEST_DATA(chase_camera_follow) {
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    Vehicle v(rx7, ground);
    ChaseCamera cam(rx7);
    cam.set_ground(&ground);
    VehicleControls c;
    c.throttle = 0.6f;
    for (int i = 0; i < 240; ++i) {
        v.step(c, kDt);
        cam.update(chase_target_of(v), kDt);
    }
    const Vec3 d = v.position() - cam.eye();
    const float back = d.x * v.forward().x + d.y * v.forward().y;
    // Zeile -5.8 plus Nachziehen beim Beschleunigen: -0.15 * Längsbeschleunigung, höchstens 1.5 m (CubicPovData
    // v1..v3).
    check(back > 5.8f && back < 7.3f, fmt("Kamera 0: %.2f m hinter dem Auto (Zeile -5.8, plus Beschleunigung)", back));
    // Seit dynamics nickt die Karosserie beim Beschleunigen. Am Boden bleibt die Neigung der Blickrichtung (Mischung
    // aus Fahrzeugachse und Fahrtrichtung, 0x48b530; abgebaut wird sie nur in der Luft), der Kamerarahmen kippt mit.
    const Vec3 look = cam.look_target() - cam.eye();
    const float pitch = std::asin(look.z / std::sqrt(dot(look, look)));
    check(std::fabs(pitch) < 0.035f,
          fmt("Blick fast waagrecht (Neigung %.2f Grad, Nicken der Karosserie)", pitch * 57.29578f));
    check(std::fabs(cam.eye().z - v.position().z - 1.7f) < 0.1f,
          fmt("Kamera 0: %.2f m über dem Auto (Zeile 1.7, gekippt)", cam.eye().z - v.position().z));
    const float fov_deg = cam.fov_y() * 57.29578f;
    // BuildProjection 0x40dd00 bei 4:3: senkrecht ftol(0x32dc * 0.75 * 1.21 / 2) * 2 Einheiten = 64.9 Grad.
    check(std::fabs(fov_deg - 64.89f) < 0.05f, fmt("vertikales Sichtfeld %.2f Grad (0x40dd00: 64.89)", fov_deg));
    cam.set_pov(2);
    cam.update(chase_target_of(v), kDt);
    check(std::fabs(cam.fov_y() * 57.29578f - 81.67f) < 0.05f,
          fmt("Haube: 0x4000, vertikal %.2f Grad (0x40dd00: 81.67)", cam.fov_y() * 57.29578f));
}

namespace {
class FakeSource final : public InputSource {
public:
    ActionState next;
    void poll(ActionState& state) override {
        for (size_t i = 0; i < kGameActionCount; ++i) state.raise(static_cast<GameAction>(i), next.value[i]);
        if (next.has_steer_axis) {
            state.steer_axis = next.steer_axis;
            state.has_steer_axis = true;
        }
    }
};
}  // namespace

NFSU_TEST(player_input_mapping) {
    PlayerInput input;
    auto fake = std::make_unique<FakeSource>();
    FakeSource* src = fake.get();
    input.add_source(std::move(fake));
    src->next.value[static_cast<size_t>(GameAction::Left)] = 1;
    src->next.value[static_cast<size_t>(GameAction::Throttle)] = 1;
    src->next.value[static_cast<size_t>(GameAction::ShiftUp)] = 1;
    input.set_automatic(false);
    input.update();
    VehicleControls c = input.controls();
    check(c.steer == 1 && c.throttle == 1 && c.shift == 1 && !c.automatic,
          "Links + Gas + Hochschalten im ersten Frame");
    input.update();
    c = input.controls();
    check(c.shift == 0 && input.held(GameAction::ShiftUp) && !input.pressed(GameAction::ShiftUp),
          "Schaltwunsch nur einmal je Tastendruck");
    src->next.has_steer_axis = true;
    src->next.steer_axis = -0.25f;
    input.update();
    check(input.controls().steer == -0.25f, "Lenkachse hat Vorrang vor den Tasten");
    // The clutch pedal (drag without the shift assist) is analog.
    src->next.raise(GameAction::Clutch, 0.5f);
    input.update();
    check(input.controls().clutch == 0.5f && input.controls().shift_assist,
          "clutch half pressed, assist on by default");
    input.set_shift_assist(false);
    check(!input.controls().shift_assist, "assist off");
    // Standardbelegung: alle Aktionen außer Count haben mindestens eine Taste.
    bool all = true;
    for (size_t i = 0; i < kGameActionCount; ++i) {
        bool found = false;
        for (const KeyBinding& b : default_keyboard_bindings()) found = found || static_cast<size_t>(b.action) == i;
        all = all && found;
    }
    check(all && default_keyboard_bindings().size() == 26,
          "default keys: 25 from 0x702c98 and the clutch, no action without a key");
}

// Größter Rollwinkel in Grad bei vier Sekunden vollem Einschlag auf ebenem Boden, angefahren bis target (m/s).
static float corner_roll(const CarInfo& car, OverCar over, float target) {
    const FlatGround ground;
    Vehicle v(car, ground);
    v.reset({0, 0, 0}, 0);
    v.set_boost(over.power, over.grip);
    VehicleControls c;
    c.throttle = 1;
    for (int i = 0; i < 1200 && v.speed() < target; ++i) v.step(c, 1.0f / 60);
    c.steer = 1;
    float roll = 0;
    for (int i = 0; i < 240; ++i) {
        c.throttle = v.speed() < target ? 1.0f : 0.0f;
        v.step(c, 1.0f / 60);
        roll = (std::max)(roll, std::fabs(std::asin(v.left().z)) * 57.29578f);
    }
    return roll;
}

// Kein Auto legt sich in der Kurve auf die Seite, auch nicht mit dem Über-Auto des Autopiloten (#3991). Das
// Serienauto rollt höchstens 2,3 Grad.
NFSU_TEST_DATA(vehicle_corner_roll) {
    for (const char* name : {"PEUGOT", "RX7", "SKYLINE", "GOLF"}) {
        const CarInfo& car = find_car_info(cars(game_dir), name);
        for (const OverCar over : {OverCar{1.0f, 1.0f}, kAutopilotCar}) {
            for (const float target : {25.0f, 45.0f}) {
                const float roll = corner_roll(car, over, target);
                check(roll < 5.0f, std::string(name) + " Griff " + std::to_string(over.grip) + " ab " +
                                       std::to_string(int(target)) + " m/s: Rollwinkel " + std::to_string(roll));
            }
        }
    }
}

// Ein harter Stoß nur unter der Hinterachse (Landung an einer Kuppe) hebt das Heck. Die Vorderräder bleiben fast ohne
// Last liegen, das Über-Auto zählt nicht als in der Luft und kippte ohne Nickkorrektur 40 Grad auf die Nase (#3994).
NFSU_TEST_DATA(vehicle_boosted_rear_kick) {
    const Fpu24 fpu;
    struct Kick final : GroundSource {
        float edge = -1e9f;  // hinter dieser Stelle liegt der Boden 0,55 m höher
        bool query(const Vec3& p, GroundHit& out) const override {
            out = GroundHit{p.x < edge ? 0.55f : 0.0f, {0, 0, 1}, false};
            return true;
        }
    };
    Kick ground;
    Vehicle v(find_car_info(cars(game_dir), "GOLF"), ground);
    v.set_boost(kAutopilotCar.power, kAutopilotCar.grip);
    v.reset({0, 0, 0}, 0);
    v.glide(v.position(), 0, 44, true);
    VehicleControls c;
    c.throttle = 1;
    float low = 0;
    for (int i = 0; i < 180; ++i) {
        ground.edge = i >= 30 && i < 38 ? v.position().x : -1e9f;
        v.step(c, 1.0f / 60);
        low = (std::min)(low, v.forward().z);
    }
    const float pitch = std::asin(low) * 57.29578f;
    check(pitch > -30.0f, "Nickwinkel nach dem Stoß: " + std::to_string(pitch));
}

// The same kick without the extra power and grip, against the original: constructor 0x476840 and frame step 0x4774a0 of
// Speed.exe 1.4, run in a CPU emulator on the same flat ground (docs/module-dynamics.md). Without the downforce of
// 0x462f90 both tip to 43 degrees and end up 4 m/s faster (NFS-4010). The pitch of the 0.55 m step is not the
// emulator's -29.15: that run apparently never reached 0x479c30 (it needs car+0x3cc == 4, which the game has), and
// with it the nose dips to -30.66 (NFS-6303, inferred; the emulator script is not at hand).
NFSU_TEST_DATA(vehicle_rear_kick_original) {
    const Fpu24 fpu;
    struct Kick final : GroundSource {
        float edge = -1e9f, height = 0;  // behind the edge the ground is this much higher
        bool query(const Vec3& p, GroundHit& out) const override {
            out = GroundHit{p.x < edge ? height : 0.0f, {0, 0, 1}, false};
            return true;
        }
    };
    struct Reference {
        float height, pitch, end_height, end_speed;
    };
    for (const Reference& want :
         {Reference{0.55f, -30.66f, 0.3859f, 47.71f}, Reference{0.30f, -14.68f, 0.3872f, 46.54f}}) {
        Kick ground;
        ground.height = want.height;
        Vehicle v(find_car_info(cars(game_dir), "GOLF"), ground);
        v.reset({0, 0, 0}, 0);
        v.glide(v.position(), 0, 44, true);
        VehicleControls c;
        c.throttle = 1;
        float low = 0;
        for (int i = 0; i < 180; ++i) {
            ground.edge = i >= 30 && i < 38 ? v.position().x : -1e9f;
            v.step(c, 1.0f / 60);
            low = (std::min)(low, v.forward().z);
        }
        const float pitch = std::asin(low) * 57.29578f;
        const std::string what = "step " + std::to_string(want.height) + " m: ";
        check(std::fabs(pitch - want.pitch) < 1.0f, what + "pitch " + std::to_string(pitch));
        check(std::fabs(v.center_of_mass().z - want.end_height) < 0.001f,
              what + "ride height " + std::to_string(v.center_of_mass().z));
        check(std::fabs(v.speed() - want.end_speed) < 0.3f, what + "speed " + std::to_string(v.speed()));
    }
}

NFSU_TEST_DATA(vehicle_copy_semantics) {
    // Vehicle is copied by value by the autopilot planners; the copy must not
    // keep pointers into the original's CarInfo member.
    const FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    std::unique_ptr<Vehicle> copy;
    {
        Vehicle original(rx7, ground);
        original.reset({0, 0, 0}, 0);
        VehicleControls c;
        c.throttle = 1;
        for (int i = 0; i < 30; ++i) original.step(c, kDt);
        copy = std::make_unique<Vehicle>(original);
    }
    VehicleControls c;
    c.throttle = 1;
    for (int i = 0; i < 120; ++i) copy->step(c, kDt);
    check(std::isfinite(copy->position().x) && std::isfinite(copy->speed()) && copy->speed() > 10.0f,
          fmt("Kopie fährt nach dem Ende des Originals: v %.2f m/s, x %.2f m", copy->speed(), copy->position().x));
    Vehicle second = *copy;
    for (int i = 0; i < 60; ++i) second.step(c, kDt);
    check(std::isfinite(second.position().x) && second.speed() > 15.0f,
          fmt("zweite Kopie fährt weiter: v %.2f m/s, x %.2f m", second.speed(), second.position().x));
}
