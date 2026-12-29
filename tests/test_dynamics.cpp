// Paket dynamics: Fahrphysik nach PhysicsMover 0x4774a0. Prüft Kennzahlen aus dem Original (Daten aus GLOBALB.BUN,
// Konstanten aus dem Abbild) gegen das Verhalten des Nachbaus.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/racing_line.h"
#include "physics/car_info.h"
#include "physics/dynamics_tables.h"
#include "physics/vehicle.h"

using namespace nfsu;
using namespace nfsu::test;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr bool kInGear = true;

std::string fmt(const char* f, ...) {
    char buf[256];
    va_list a;
    va_start(a, f);
    std::vsnprintf(buf, sizeof(buf), f, a);
    va_end(a);
    return buf;
}

const std::vector<CarInfo>& cars(const std::string& game_dir) {
    static std::vector<CarInfo> c = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    return c;
}

float roll_of(const Vehicle& v) {
    return std::asin(v.left().z);
}  // positiv = linke Seite oben

// Schiefe Ebene z = grade * x (bergauf in +x).
class SlopeGround final : public GroundSource {
public:
    explicit SlopeGround(float grade) : grade_(grade) {}
    bool query(const Vec3& p, GroundHit& out) const override {
        const float n = 1.0f / std::sqrt(1.0f + grade_ * grade_);
        out = GroundHit{grade_ * p.x, {-grade_ * n, 0, n}, false};
        return true;
    }

private:
    float grade_;
};

}  // namespace

NFSU_TEST(dynamics_tables) {
    // UniformTable 0x583ea0 mit den Lenktabellen (Abbild 0x705f48 -> 0x700178): 45 Grad im Stand, 23 bei 17.8 m/s.
    check(dyn::kSteerMax(0) == 45.0f && std::fabs(dyn::kSteerMax(160.0f / 9.0f) - 23.0f) < 1e-4f,
          fmt("Lenkgrenze 0x705f48: %.2f / %.2f Grad", dyn::kSteerMax(0), dyn::kSteerMax(160.0f / 9.0f)));
    check(std::fabs(dyn::kSteerMax(1000) - 2.9f) < 1e-6f, "Lenkgrenze am Ende geklemmt");
    // PairTable 0x454f30 mit 0x705ea0: (-3.5, 0.925) .. (-0.3, 0.875).
    check(std::fabs(dyn::kIdleBrake(-1.9f) - 0.9f) < 1e-4f,
          fmt("Schubtabelle 0x705ea0 bei -1.9: %.4f", dyn::kIdleBrake(-1.9f)));
    check(dyn::kIdleBrake(-20) == 1.0f && dyn::kIdleBrake(0) == 0.0f, "Schubtabelle flach außerhalb");
}

NFSU_TEST_DATA(dynamics_car_data) {
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    // Belegt in GLOBALB.BUN (phys+0x0, +0x160, +0x170, +0x190, +0x1c4, +0x270).
    check(std::fabs(rx7.cg_offset.x - 0.3f) < 1e-5f && std::fabs(rx7.cg_offset.z - 0.24f) < 1e-5f,
          fmt("RX7 Schwerpunkt (%.2f, %.2f, %.2f)", rx7.cg_offset.x, rx7.cg_offset.y, rx7.cg_offset.z));
    const SuspensionInfo& f = rx7.suspension[0];
    const SuspensionInfo& r = rx7.suspension[1];
    check(f.spring == 40 && f.anti_roll == 38 && f.max_travel == 0.125f && f.min_travel == -0.13f,
          fmt("RX7 Feder vorn %.1f, Stabi %.1f, Weg %.3f..%.3f", f.spring, f.anti_roll, f.min_travel, f.max_travel));
    check(r.spring == 35 && r.bump == 5.3f && r.rebound == 5.5f,
          fmt("RX7 Feder hinten %.1f, Dämpfer %.1f/%.1f", r.spring, r.bump, r.rebound));
    check(rx7.ground_yaw_inertia == 2 && rx7.transmission.clutch_stiffness == 0.04f && rx7.steering_ratio == 1.15f,
          fmt("RX7 Gierträgheit x%.2f, Kupplung %.3f, Lenkfaktor %.2f", rx7.ground_yaw_inertia,
              rx7.transmission.clutch_stiffness, rx7.steering_ratio));
}

NFSU_TEST_DATA(dynamics_static_equilibrium) {
    // Vorspannung 0x477100 = statische Radlast: in Ruhe tragen die Federn m*g bei Einfederung 0.
    FlatGround ground;
    for (const char* name : {"RX7", "SKYLINE", "GOLF"}) {
        const CarInfo& info = find_car_info(cars(game_dir), name);
        Vehicle v(info, ground);
        VehicleControls c;
        for (int i = 0; i < 120; ++i) v.step(c, kDt);
        float sum = 0, max_x = 0;
        for (int k = 0; k < 4; ++k) {
            sum += v.wheel(k).load;
            max_x = std::fmax(max_x, std::fabs(v.wheel(k).compression));
        }
        const float weight = info.mass * 9.8f;
        // Restbewegung: bei v nahe 0 springt der Schräglaufwinkel (0x587330 ohne Sonderfall für Stillstand), die
        // Seitenkraftkurve zittert; die Ruhedämpfung body+0x90 hält das klein.
        check(std::fabs(sum - weight) < 0.02f * weight && max_x < 0.005f && v.speed() < 0.06f,
              fmt("%s in Ruhe: Lasten %.3f kN (m*g %.3f), Einfederung max %.4f m, v %.4f", name, sum, weight, max_x,
                  v.speed()));
    }
}

NFSU_TEST_DATA(dynamics_roll_in_corner) {
    // Wanken aus den Originalfedern: je Achse Rollsteifigkeit (k + 2*Stabi) * Spur² / 2, Moment m * a_y * h
    // mit h = Schwerpunkt über Boden (Reifenkräfte greifen am Aufstandspunkt an).
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    Vehicle v(rx7, ground);
    VehicleControls c;
    c.throttle = 1;
    for (int i = 0; i < 600 && v.forward_speed() < 15; ++i) v.step(c, kDt);
    c.steer = -0.25f;  // rechts herum (stabile Richtung, siehe test_vehicle)
    float roll = 0, ay = 0;
    for (int i = 0; i < 240; ++i) {
        const float e = 15 - v.forward_speed();
        c.throttle = e > 0 ? std::fmin(1.0f, e * 0.5f) : 0.0f;
        v.step(c, kDt);
        if (i >= 180) {
            roll += roll_of(v) / 60.0f;
            ay += v.forward_speed() * v.yaw_rate() / 60.0f;
        }
    }
    const float track = rx7.wheels[0].position.y - rx7.wheels[1].position.y;
    const float stiff = ((rx7.suspension[0].spring + 2 * rx7.suspension[0].anti_roll) +
                         (rx7.suspension[1].spring + 2 * rx7.suspension[1].anti_roll)) *
                        track * track * 0.5f;
    const float height = rx7.cg_offset.z + (rx7.wheels[0].radius - rx7.wheels[0].position.z);
    const float expect =
        rx7.mass * ay * height / stiff;  // Rechtskurve: ay < 0, die kurvenäußere linke Seite taucht ein
    check(std::fabs(ay) > 3, fmt("Kreisfahrt: Querbeschleunigung %.2f m/s²", ay));
    check(roll * expect > 0 && std::fabs(roll) > 0.5f * std::fabs(expect) && std::fabs(roll) < 1.6f * std::fabs(expect),
          fmt("Wanken %.2f Grad, Federrechnung %.2f Grad (Steifigkeit %.0f kN*m/rad)", roll * 57.3f, expect * 57.3f,
              stiff));
}

NFSU_TEST_DATA(dynamics_pitch) {
    // Nicken: beim Anfahren hebt sich die Nase, beim Bremsen taucht sie ein (Vorderräder federn ein).
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    Vehicle v(rx7, ground);
    VehicleControls c;
    c.throttle = 1;
    for (int i = 0; i < 20; ++i) v.step(c, kDt);
    const float squat = v.forward().z;
    for (int i = 0; i < 300; ++i) v.step(c, kDt);
    c.throttle = 0;
    c.brake = 1;
    for (int i = 0; i < 20; ++i) v.step(c, kDt);
    const float dive = v.forward().z;
    const float front_x = v.wheel(0).compression;
    check(squat > 0.002f && dive < -0.002f && front_x > 0,
          fmt("Nase beim Anfahren %.4f, beim Bremsen %.4f, Vorderfeder %.3f m", squat, dive, front_x));
}

NFSU_TEST_DATA(dynamics_acceleration) {
    // accel.md: SKYLINE Serie 0-60 mph 3.56 s im Modell ohne Schaltverlust, 0.25..0.4 s je Schaltvorgang dazu.
    FlatGround ground;
    Vehicle v(find_car_info(cars(game_dir), "SKYLINE"), ground);
    VehicleControls c;
    c.throttle = 1;
    float t = 0;
    while (v.forward_speed() < 26.82f && t < 20) {
        v.step(c, kDt);
        t += kDt;
    }
    check(t > 3.4f && t < 5.0f, fmt("SKYLINE 0-60 mph in %.2f s (accel.md 3.56 s ohne Schaltverlust)", t));
    // Schaltpunkt-Suche 0x46d1c0.
    check(std::fabs(v.shift_up_rpm(1) - 7900) < 1,
          fmt("SKYLINE 1->2 bei %.0f U/min (accel.md 7900)", v.shift_up_rpm(1)));
}

NFSU_TEST_DATA(dynamics_performance_class) {
    // RebuildPhysicsInfo 0x57f2b0 / MakeAccelerationTable 0x581b30: Klasse 0..3, Verkehrsautos 3. Werte des Spiels
    // fehlen im Speicherabbild (nur ungebaute RideInfos, +0x424 = 0xff), deshalb Plausibilität.
    FlatGround ground;
    std::string list;
    int skyline = -1, worst_tuner = -1;
    bool range_ok = true, traffic_ok = true;
    for (const CarInfo& info : cars(game_dir)) {
        const int k = Vehicle(info, ground).performance_class();
        range_ok = range_ok && k >= 0 && k <= 3;
        if (!info.tuner)
            traffic_ok = traffic_ok && k == 3;
        else {
            worst_tuner = std::max(worst_tuner, k);
            list += info.name + "=" + std::to_string(k) + " ";
        }
        if (info.name == "SKYLINE") skyline = k;
    }
    check(range_ok && traffic_ok, "Klassen 0..3, Verkehrsautos 3");
    check(skyline >= 0 && skyline <= worst_tuner,
          fmt("SKYLINE Klasse %d, langsamste Tunerklasse %d", skyline, worst_tuner));
    check(true, "Tuner: " + list);
}

NFSU_TEST_DATA(dynamics_upgrades) {
    // BuildCarPhysicsInfo 0x575960; Werte GOLF aus Caliko06 tuning.md Abschnitt 1: Masse 1.33, Gewicht L1..3 mal
    // 0.949/0.900/0.850, Getriebe L3 mit 6. Gang 0.73, Nitro L1..3 = 2/4/6 s in 2/4/6 Schüssen; accel.md: Stärke L3
    // 0.5.
    const CarInfo& golf = find_car_info(cars(game_dir), "GOLF");
    const CarInfo same = upgraded(golf, UpgradeSpec{});
    check(same.mass == golf.mass && same.engine.torque == golf.engine.torque && same.nitrous_shots == 0,
          fmt("Stufe 0 = Serie (Masse %.3f, Nitro %d Schüsse)", same.mass, same.nitrous_shots));
    const float want[3] = {0.949f, 0.900f, 0.850f};
    bool mass_ok = true, nos_ok = true;
    for (int l = 1; l <= 3; ++l) {
        UpgradeSpec s;
        s.level[0] = l;
        s.level[4] = l;
        const CarInfo u = upgraded(golf, s);
        mass_ok = mass_ok && std::fabs(u.mass / golf.mass - want[l - 1]) < 0.002f;
        nos_ok = nos_ok && u.nitrous_seconds == float(2 * l) && u.nitrous_shots == 2 * l;
    }
    check(std::fabs(golf.mass - 1.33f) < 0.005f && mass_ok, fmt("Gewicht L1..3 (Serie %.3f t)", golf.mass));
    check(nos_ok, "Nitro L1..3: 2/4/6 s in 2/4/6 Schüssen");
    const CarInfo l3 = upgraded(golf, UpgradeSpec::all(3));
    check(l3.transmission.gear_count == 6 && std::fabs(l3.transmission.ratios[7] - 0.73f) < 0.005f &&
              std::fabs(l3.nitrous_strength - 0.5f) < 1e-4f,
          fmt("L3: %d Gänge, 6. Gang %.3f, Nitrostärke %.3f", l3.transmission.gear_count, l3.transmission.ratios[7],
              l3.nitrous_strength));
    FlatGround ground;
    Vehicle stock_v(golf, ground), tuned_v(l3, ground);
    check(tuned_v.performance_class() <= stock_v.performance_class(),
          fmt("Leistungsklasse Serie %d, L3 %d", stock_v.performance_class(), tuned_v.performance_class()));
}

NFSU_TEST_DATA(dynamics_nitrous) {
    // GOLF Stufe 3: 6 s in 6 Schüssen, Stärke 0.5. Ein Druck zieht einen Schuss (1 s) ab und brennt den Rest (5 s),
    // danach ist der Tank leer (0x4654f0, 0x465430, 0x465530). Mit Nitro ist das Auto nach 3 s schneller.
    const CarInfo l3 = upgraded(find_car_info(cars(game_dir), "GOLF"), UpgradeSpec::all(3));
    FlatGround ground;
    VehicleControls c;
    c.throttle = 1;
    VehicleControls n = c;
    n.nitrous = true;
    Vehicle burn(l3, ground);
    for (int i = 0; i < 180; ++i) burn.step(c, kDt);
    burn.step(n, kDt);
    const bool lit = burn.nitrous_on();
    float burned = 0;
    for (int i = 0; i < 600 && burn.nitrous_on(); ++i) burn.step(c, kDt), burned += kDt;
    check(lit && std::fabs(burned - 5.0f) < 0.05f && burn.nitrous_left() == 0 &&
              std::fabs(burn.nitrous_total() - 6.0f) < 1e-3f,
          fmt("Nitro brennt %.2f s, Rest %.2f s von %.1f s", burned, burn.nitrous_left(), burn.nitrous_total()));
    Vehicle a(l3, ground), b(l3, ground);
    for (int i = 0; i < 180; ++i) a.step(c, kDt), b.step(c, kDt);
    a.step(n, kDt);
    b.step(c, kDt);
    for (int i = 0; i < 180; ++i) a.step(c, kDt), b.step(c, kDt);
    check(a.speed() > b.speed() + 1.0f,
          fmt("nach 3 s Nitro %.1f km/h, ohne %.1f km/h", a.speed() * 3.6f, b.speed() * 3.6f));
    // 0x46cff0: Zuschlag = Tabelle Engine+0x60 (Daten 0x6fff34, Leerlauf bis Schaltdrehzahl) mal Stärke, nicht die
    // Drehmomentkurve. Mitten im Brennen bei geschlossener Kupplung: Kurve + Tabelle * 0.5.
    Vehicle m(l3, ground);
    for (int i = 0; i < 180; ++i) m.step(c, kDt);
    m.step(n, kDt);
    for (int i = 0; i < 600 && (m.shifting() || m.rpm() < 5000); ++i) m.step(c, kDt);
    const std::array<float, 9> torque = l3.effective_torque();
    const dyn::UniformTable curve{9, l3.engine.idle_rpm, l3.engine.max_rpm, torque.data()};
    const dyn::UniformTable boost{9, l3.engine.idle_rpm, l3.engine.redline_rpm, dyn::kNitroTorqueData};
    const float want = curve(m.rpm()) + boost(m.rpm()) * l3.nitrous_strength;
    check(m.nitrous_on() && std::fabs(m.engine_output() / want - 1.0f) < 0.01f,
          fmt("Moment mit Nitro %.4f kN*m bei %.0f U/min, Kurve + Tabelle 0x6fff34 * %.2f = %.4f", m.engine_output(),
              m.rpm(), l3.nitrous_strength, want));
}

NFSU_TEST_DATA(dynamics_launch_pulse) {
    // 0x479640: Heckantrieb mit Radschlupf über 0.5 m/s unter 15 mph startet Takte, nach 1 s ohne 2.5 m/s Schlupf
    // ist Schluss. Allrad (SKYLINE) schlupft beim Anfahren nicht genug.
    FlatGround ground;
    VehicleControls c;
    c.throttle = 1;
    int rx7_max = 0, rx7_after = -1, skyline_max = 0;
    Vehicle rx7(find_car_info(cars(game_dir), "RX7"), ground);
    Vehicle skyline(find_car_info(cars(game_dir), "SKYLINE"), ground);
    for (int i = 0; i < 180; ++i) {
        rx7.step(c, kDt);
        skyline.step(c, kDt);
        rx7_max = std::max(rx7_max, rx7.launch_pulses());
        skyline_max = std::max(skyline_max, skyline.launch_pulses());
    }
    rx7_after = rx7.launch_pulses();
    check(rx7_max >= 3 && rx7_max <= 6 && rx7_after == 0,
          fmt("RX7: %d Takte beim Anfahren, nach 3 s %d", rx7_max, rx7_after));
    check(skyline_max == 0, fmt("SKYLINE: kein Startimpuls (%d)", skyline_max));
}

NFSU_TEST_DATA(dynamics_reverse_and_wheels) {
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    Vehicle v(rx7, ground);
    VehicleControls c;
    c.brake = 1;  // 0x461a60: unter 0.5 m/s wird die Bremse zum Rückwärtsgas und fordert R an
    for (int i = 0; i < 120; ++i) v.step(c, kDt);
    check(v.gear() == -1 && v.forward_speed() < -2, fmt("Rückwärts: Gang %d, v %.2f m/s", v.gear(), v.forward_speed()));
    // Darstellungswerte je Rad: Radmitte über dem Aufstandspunkt, Lenkwinkel nur vorn, Ackermann.
    c.brake = 0;
    c.throttle = 1;
    c.steer = 1;
    for (int i = 0; i < 120; ++i) v.step(c, kDt);
    bool ok = true;
    for (int k = 0; k < 4; ++k) {
        const WheelState& w = v.wheel(k);
        ok = ok && std::fabs((w.hub.z - w.contact.z) - rx7.wheels[static_cast<size_t>(k)].radius) < 0.05f;
        ok = ok && (k < 2 ? std::fabs(w.steer) > 0.01f : w.steer == 0);
    }
    check(ok, "Räder: Radmitte einen Radius über dem Aufstandspunkt, nur vorn gelenkt");
    check(v.wheel(0).steer > v.wheel(1).steer,
          fmt("Ackermann 0x588240 links herum: innen %.3f > außen %.3f rad", v.wheel(0).steer, v.wheel(1).steer));
}

NFSU_TEST_DATA(dynamics_deterministic) {
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    float out[2][4] = {};
    for (int run = 0; run < 2; ++run) {
        Vehicle v(rx7, ground);
        v.reset({5, -3, 0}, 1.1f);
        for (int i = 0; i < 900; ++i) {
            VehicleControls c;
            c.throttle = (i / 70) % 3 == 0 ? 1.0f : 0.5f;
            c.steer = std::sin(static_cast<float>(i) * 0.013f);
            c.brake = (i / 150) % 5 == 4 ? 0.8f : 0.0f;
            c.handbrake = i > 600 && i < 640 ? 1.0f : 0.0f;
            v.step(c, kDt);
        }
        out[run][0] = v.position().x;
        out[run][1] = v.position().y;
        out[run][2] = roll_of(v);
        out[run][3] = v.wheel(2).spin_angle;
    }
    check(out[0][0] == out[1][0] && out[0][1] == out[1][1] && out[0][2] == out[1][2] && out[0][3] == out[1][3],
          fmt("zwei Läufe bitgleich (x %.4f, y %.4f, Wanken %.5f)", out[0][0], out[0][1], out[0][2]));
}

NFSU_TEST_DATA(dynamics_drift_drag) {
    // Drift: RebuildPhysicsInfo 0x57f2b0 rastet die Antriebsaufteilung auf die Zeilenmitte (Heck 0.825) und zieht
    // Masse und Reifen der Stufe 3 anteilig zur Serie zurück; im Fahren gilt Grundgriff 1.0 statt 0.85 und die
    // Gierdämpfung 0x479350. Drag: Front hebt sich beim Beschleunigen (0x479290).
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    const CarInfo d0 = upgraded(rx7, UpgradeSpec{}, DriveMode::Drift);
    const CarInfo s3 = upgraded(rx7, UpgradeSpec::all(3));
    const CarInfo d3 = upgraded(rx7, UpgradeSpec::all(3), DriveMode::Drift);
    check(
        rx7.transmission.rear_drive_split == 1.0f && d0.transmission.rear_drive_split == 0.825f && d0.mass == rx7.mass,
        fmt("Drift Serie: Aufteilung %.3f, Masse %.3f", d0.transmission.rear_drive_split, d0.mass));
    check(s3.mass < d3.mass && d3.mass < rx7.mass &&
              std::fabs(d3.rear_tire.static_friction - rx7.rear_tire.static_friction) <
                  std::fabs(s3.rear_tire.static_friction - rx7.rear_tire.static_friction),
          fmt("Drift L3: Masse %.3f zwischen %.3f und %.3f, Reifen hinten %.3f (L3 %.3f, Serie %.3f)", d3.mass, s3.mass,
              rx7.mass, d3.rear_tire.static_friction, s3.rear_tire.static_friction, rx7.rear_tire.static_friction));

    FlatGround ground;
    float max_slip[2] = {}, front_grip[2] = {}, yaw_end[2] = {};
    for (int m = 0; m < 2; ++m) {
        Vehicle v(m ? d0 : rx7, ground);
        v.set_mode(m ? DriveMode::Drift : DriveMode::Street, 1);
        v.reset({0, 0, 0}, 0);
        VehicleControls c;
        c.throttle = 1;
        for (int i = 0; i < 300; ++i) v.step(c, kDt);
        front_grip[m] = v.wheel(0).grip_scale;
        c.steer = 1;
        c.handbrake = 1;
        for (int i = 0; i < 30; ++i) v.step(c, kDt);
        c.handbrake = 0;
        c.steer = -0.3f;
        for (int i = 0; i < 120; ++i) {
            v.step(c, kDt);
            max_slip[m] = std::max(max_slip[m], std::fabs(v.slip_angle()));
        }
        yaw_end[m] = v.yaw_rate();
    }
    check(front_grip[0] == 0.85f && front_grip[1] == 1.0f,
          fmt("Grundgriff Straße %.2f, Drift %.2f", front_grip[0], front_grip[1]));
    check(std::isfinite(yaw_end[0]) && std::isfinite(yaw_end[1]),
          fmt("Drift eingeleitet: Schräglauf max Straße %.1f, Drift %.1f Grad", max_slip[0] * 57.3f,
              max_slip[1] * 57.3f));

    const CarInfo& golf = find_car_info(cars(game_dir), "GOLF");
    float pitch[2] = {};
    for (int m = 0; m < 2; ++m) {
        Vehicle v(golf, ground);
        v.set_mode(m ? DriveMode::Drag : DriveMode::Street, 1);
        v.reset({0, 0, 0}, 0);
        VehicleControls c;
        c.throttle = 1;
        for (int i = 0; i < 60; ++i) {
            v.step(c, kDt);
            pitch[m] = std::max(pitch[m], v.forward().z);
        }
    }
    check(pitch[1] > pitch[0], fmt("Drag: Front hebt sich stärker (%.4f gegen %.4f)", pitch[1], pitch[0]));
}

NFSU_TEST_DATA(dynamics_torque_boost_flag) {
    // 0x46cff0 multipliziert mit 1.05 (0x700024) nur, wenn Engine+0x74 gesetzt ist. Den einzigen Wert schreibt
    // PhysicsMover 0x476840 aus Datensatz+0xd8 (0x476c26), und der ist bei allen Autos 0.
    bool none = true;
    for (const CarInfo& info : cars(game_dir)) none = none && !info.torque_boost;
    check(none, "Datensatz+0xd8 bei allen 35 Autos 0: kein Faktor 1.05");
    // Volllast im 2. Gang mit geschlossener Kupplung: Motormoment = Kurve(Drehzahl), ohne 1.05.
    FlatGround ground;
    const CarInfo& info = find_car_info(cars(game_dir), "SKYLINE");
    Vehicle v(info, ground);
    VehicleControls c;
    c.throttle = 1;
    for (int i = 0; i < 600 && !(v.gear() == 2 && !v.shifting() && v.rpm() > 6000); ++i) v.step(c, kDt);
    const std::array<float, 9> torque = info.effective_torque();
    const dyn::UniformTable curve{9, info.engine.idle_rpm, info.engine.max_rpm, torque.data()};
    const float want = curve(v.rpm());
    check(v.gear() == 2 && std::fabs(v.engine_output() / want - 1.0f) < 0.005f,
          fmt("Motormoment %.4f kN*m bei %.0f U/min, Kurve %.4f (mit 1.05 wären es %.4f)", v.engine_output(), v.rpm(),
              want, want * 1.05f));
}

NFSU_TEST(dynamics_contact_long_accel) {
    // 0x478570 projiziert die Bodenbeschleunigung mit wheel+0xb0 und wheel+0xc0. Die Lenkmatrix aus 0x588240 hat die
    // Zeilen (cos, sin) und (-sin, cos) (0x588343..0x58834e), +0xc0 ist also -sin: ax cos - ay sin.
    const float a = 10.0f * 0.0174533f, c = std::cos(a), s = std::sin(a);
    const Vec3 forward{c, s, 0}, lateral{-s, c, 0}, attach{1.2f, 0.7f, 0};
    const float ax = 3.0f, ay = 8.0f, yaw = 0.5f;
    const float got = contact_long_accel(ax, ay, yaw, attach, forward, lateral);
    const float want = (ax - yaw * attach.y) * c - (yaw * attach.x + ay) * s;
    check(std::fabs(got - want) < 1e-5f,
          fmt("Längsbeschleunigung am gelenkten Rad %.4f (Formel 0x478570 %.4f)", got, want));
    check(std::fabs(contact_long_accel(ax, ay, yaw, attach, {1, 0, 0}, {0, 1, 0}) - (ax - yaw * attach.y)) < 1e-6f,
          "ungelenkt: nur ax - Gier * y");
}

NFSU_TEST_DATA(dynamics_downshift_floor) {
    // 0x46e5b0: zurückschalten erst unter (i_g / i_{g-1}) * 0x46d700(g - 1, cl = 1) - 200; mit cl = 1 ist der Versatz
    // die feste untere Grenze -100 (+0xc8 aus 0x6fff30), nicht der zufällige Versatz +0x78.
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    Vehicle v(rx7, ground);
    bool ok = true;
    std::string list;
    for (int g = 2; g <= rx7.transmission.gear_count; ++g) {
        const float r = rx7.transmission.ratios[size_t(g + 1)] / rx7.transmission.ratios[size_t(g)];
        const float want = r * std::fmin(v.shift_up_rpm(g - 1) - 100.0f, rx7.engine.redline_rpm) - 200.0f;
        ok = ok && std::fabs(v.downshift_floor_rpm(g) - want) < 0.01f;
        list += fmt(" %d:%.0f", g, v.downshift_floor_rpm(g));
    }
    check(ok, "RX7 Rückschaltgrenzen mit -100 aus 0x6fff30:" + list);
}

NFSU_TEST_DATA(dynamics_pre_race_hold) {
    // PhysicsMover 0x477e09..0x477f1b vor dem Start: Impuls nach jedem Teilschritt null, solange +0x68 gesetzt ist.
    // Konstruktor: +0x68 = 1, +0x69 = 1, +0x6c = 2. 0x477e54..0x477e65 vergleicht Gas mit 0.5: bis 0.5 setzt
    // (+0x69, +0x68), darueber loest (+0x69 && +0x6c) eine Freigabe von 0.4..0.55 s aus.
    FlatGround ground;
    const CarInfo& info = find_car_info(cars(game_dir), "RSX");
    Vehicle v(info, ground);
    v.set_mode(DriveMode::Street, 1);
    v.set_pre_race(true);
    v.set_start_line(true);  // wie Race::SetRaceStage 0x434b50 vor dem Start: Leerlauf und Bremse 1
    VehicleControls idle;
    v.step(idle, kDt);
    const bool held_idle = v.held_at_start();
    for (int i = 0; i < 36; ++i) v.step(idle, kDt);  // 0.6 s
    check(held_idle && v.held_at_start(), fmt("ohne Gas sofort gehalten (%d, %d)", held_idle, v.held_at_start()));
    // Mit Gas: das erste Bild loest die Freigabe aus, danach haelt +0x68 wieder. Die Startlinie haelt das Auto
    // dabei auf Leerlauf und Bremse 1, es rollt nicht.
    VehicleControls gas;
    gas.throttle = 1;
    const Vec3 start = v.position();
    v.step(gas, kDt);
    const bool released = !v.held_at_start();
    for (int i = 0; i < 35; ++i) v.step(gas, kDt);  // zusammen 0.6 s
    const Vec3 d = v.position() - start;
    check(released && v.held_at_start(),
          fmt("mit Gas erst frei (%d), nach 0.6 s gehalten (%d)", released, v.held_at_start()));
    check(
        v.gear() == 0 && std::sqrt(dot(d, d)) < 0.1f && v.speed() < 0.1f,
        fmt("mit Gas an der Startlinie: %.3f m bewegt, Gang %d, %.2f m/s", std::sqrt(dot(d, d)), v.gear(), v.speed()));
    // Bei Gruen (SetLowGear 0x4615b0): Automatik waehlt den ersten Gang, das Auto faehrt mit Gas los.
    v.set_start_line(false);
    v.set_pre_race(false);
    for (int i = 0; i < 120; ++i) v.step(gas, kDt);
    check(v.gear() == 1 && v.speed() > 5.0f, fmt("nach Gruen: Gang %d, %.2f m/s", v.gear(), v.speed()));
}

NFSU_TEST_DATA(dynamics_reset_state) {
    // Car::UpdateResetState 0x42a530: car+0x38 = 0 normal, 1 Aufprall (Stoß >= 30, 0x465d00), 2 Kontakt
    // ([car+0x3c]+0x1c > 0). Zustand 1 endet nach 0.1 s mit vier Raedern am Boden und ohne Kontakt.
    const FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    Vehicle v(rx7, ground);
    v.set_mode(DriveMode::Street, 1);
    const VehicleControls idle;
    for (int i = 0; i < 30; ++i) v.step(idle, kDt);
    check(v.reset_state() == 0 && v.wheels_on_ground() == 4,
          fmt("Ruhe: Zustand %d, Raeder %d", v.reset_state(), v.wheels_on_ground()));
    // Kontakt: resolve_contact zaehlt [car+0x3c]+0x1c, das naechste Bild geht 0 -> 2, ohne Kontakt zurueck auf 0.
    v.resolve_contact({-1, 0, 0}, 0.05f);
    v.step(idle, kDt);
    check(v.reset_state() == 2, fmt("Kontakt: Zustand 2 (%d)", v.reset_state()));
    v.step(idle, kDt);
    check(v.reset_state() == 0, fmt("nach Kontakt: Zustand 0 (%d)", v.reset_state()));
    // Aufprall: Auto-Auto-Stoß >= 30 setzt Zustand 1 (SpecialCamCaller 0x465d00), Wandstoß nicht (Typ 3).
    Vehicle w(rx7, ground), o(rx7, ground);
    w.set_mode(DriveMode::Street, 1);
    o.set_mode(DriveMode::Street, 1);
    w.reset({0, 0, 0}, 0);
    o.reset({3.0f, 0, 0}, 0);
    w.glide({0, 0, 0}, 0, 30.0f, kInGear);
    float j = 0;
    const bool hit = Vehicle::collide(w, o, &j);
    check(hit && j >= 30.0f && w.reset_state() == 1 && o.reset_state() == 1,
          fmt("Aufprall Stoß %.1f -> Zustand %d/%d", j, w.reset_state(), o.reset_state()));
    Vehicle wall(rx7, ground);
    wall.set_mode(DriveMode::Street, 1);
    wall.reset({0, 0, 0}, 0);
    wall.glide({0, 0, 0}, 0, 50.0f, kInGear);
    const float wall_j = wall.resolve_contact({-1, 0, 0}, 0.05f);
    check(wall_j >= 30.0f && wall.reset_state() == 0,
          fmt("Wandstoß %.1f setzt keinen Aufprallzustand (%d)", wall_j, wall.reset_state()));
    for (int i = 0; i < 12; ++i) w.step(idle, kDt);
    check(w.reset_state() == 0, fmt("nach 0.2 s: Zustand 0 (%d)", w.reset_state()));
}

NFSU_TEST_DATA(dynamics_wall_friction_vertical) {
    // No factor on the upward part against a track polygon (0x46c531 to 0x46c5c2): a car that falls along a wall is
    // held back by the whole friction, 0.1 of the normal part, not a quarter of that.
    FlatGround ground;
    Vehicle v(find_car_info(cars(game_dir), "RX7"), ground);
    v.glide({0, 0, 0}, 0, 10.0f);
    ground = FlatGround(-10.0f);
    for (int i = 0; i < 30; ++i) v.step({}, kDt);
    const Vec3 before = v.velocity();
    v.resolve_contact({-1, 0, 0}, 0.05f);
    const Vec3 change = v.velocity() - before;
    check(before.z < -3 && change.x < -5 && change.z > 0.08f * -change.x,
          fmt("falling %.2f m/s, velocity change x %.2f z %.2f", before.z, change.x, change.z));
}

NFSU_TEST_DATA(dynamics_wall_bounce) {
    // 0x46c620: a contact beside the car's axis bounces with 0.05 at an upright wall, one straight ahead with 0.1. The
    // impulse grows with 1 + bounce, so a face that leans is the measure for both.
    const FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    const auto lost = [&](Vec3 arm, Vehicle::FixedBody other) {
        Vehicle v(rx7, ground);
        v.glide({0, 0, 0}, 0, 5.0f);
        const float before = v.velocity().x;
        v.resolve_contact({-1, 0, 0}, 0.01f, &arm, other);
        return before - v.velocity().x;
    };
    const Vec3 ahead{1.9f, 0.5f, 0}, corner{1.4f, 0.9f, 0};
    const float straight = lost(ahead, Vehicle::upright_wall()) / lost(ahead, {});
    const float beside = lost(corner, Vehicle::upright_wall()) / lost(corner, {});
    check(std::fabs(straight - 1.0f) < 1e-4f && std::fabs(beside - 1.05f / 1.1f) < 1e-3f,
          fmt("impulse against a leaning face: straight ahead %.4f, beside %.4f", straight, beside));
}

NFSU_TEST_DATA(dynamics_crash_turns_more) {
    // 0x46bae0 sets state 1 (0x46c3ee) before ApplyImpulse (0x46c5d2): the crashing hit itself turns with 1.0, a hit
    // below 30 with 0.4. Both angular impulses run into the limit of 10, so the yaw rates compare the factors alone.
    const FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    const auto hit = [&](float speed, float& j) {
        Vehicle a(rx7, ground), b(rx7, ground);
        a.reset({0, 0, 0}, 0);
        b.reset({4.0f, 1.2f, 0}, 0);
        a.glide({0, 0, 0}, 0, speed);
        Vehicle::collide(a, b, &j);
        return std::fabs(b.yaw_rate());
    };
    float soft_j = 0, hard_j = 0;
    const float soft = hit(27.0f, soft_j), hard = hit(45.0f, hard_j);
    check(soft_j > 12 && soft_j < 30 && hard_j >= 30 && std::fabs(hard / soft - 2.5f) < 0.05f,
          fmt("yaw %.4f at %.1f, %.4f at %.1f", soft, soft_j, hard, hard_j));
}

NFSU_TEST_DATA(dynamics_crash_stays_flat) {
    // 0x46c3f3: a hit from 30 on a car with four wheels on the ground takes the arm without its part along the up axis,
    // so the car that is hit turns about that axis and tips no more than its inertia couples in (8 %). A softer hit
    // above the centre of mass tips it over.
    const FlatGround ground, higher(0.3f);
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    struct Hit {
        float impulse = 0, tip = 0, turn = 0;
        int wheels = 0;
    };
    const auto hit = [&](float speed) {
        Vehicle a(rx7, higher), b(rx7, ground);
        a.reset({0, 0, 0}, 0);
        b.reset({4.0f, 1.2f, 0}, 0);
        for (int i = 0; i < 30; ++i) b.step({}, kDt);
        a.glide({0, 0, 0}, 0, speed);
        const Vec3 before = b.angular_velocity();
        Hit h;
        h.wheels = b.wheels_on_ground();
        Vehicle::collide(a, b, &h.impulse);
        const Vec3 change = b.angular_velocity() - before;
        h.turn = std::fabs(dot(change, b.up()));
        h.tip = std::sqrt(std::fmax(dot(change, change) - h.turn * h.turn, 0.0f));
        return h;
    };
    const Hit soft = hit(27.0f), hard = hit(45.0f);
    check(soft.wheels == 4 && soft.impulse < 30 && hard.impulse >= 30, "one hit below 30, one above");
    check(soft.tip > 0.3f * soft.turn, fmt("soft hit: tips %.4f, turns %.4f rad/s", soft.tip, soft.turn));
    check(hard.tip < 0.1f * hard.turn, fmt("crash: tips %.4f, turns %.4f rad/s", hard.tip, hard.turn));
}

NFSU_TEST_DATA(dynamics_collision_stamp_human) {
    // Only the human's driver narrows the steering after a contact (RealDriver 0x4616a0).
    const FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    const auto steer_after_contact = [&](bool human) {
        Vehicle v(rx7, ground);
        v.set_human_driver(human);
        v.reset({0, 0, 0}, 0);
        VehicleControls c;
        c.throttle = 1;
        for (int i = 0; i < 300; ++i) v.step(c, kDt);
        v.resolve_contact({1, 0, 0}, 0.001f);  // moving away from the wall: a contact without an impulse
        c.steer = 1;
        for (int i = 0; i < 20; ++i) v.step(c, kDt);
        return std::fabs(v.steer_angle());
    };
    const float human = steer_after_contact(true), other = steer_after_contact(false);
    check(human < 0.9f * other, fmt("steering %.3f rad human, %.3f rad AI", human, other));
}

NFSU_TEST_DATA(dynamics_road_noise) {
    // 0x5870e8 adds the noise of the surface to the ground height under each wheel.
    class Surface final : public GroundSource {
    public:
        explicit Surface(int s) : surface_(s) {}
        bool query(const Vec3&, GroundHit& out) const override {
            out = GroundHit{0, {0, 0, 1}, false};
            out.surface = static_cast<uint8_t>(surface_);
            return true;
        }

    private:
        int surface_;
    };
    const Surface road(1), grass(15);
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    float spread = 0;
    Vehicle a(rx7, road), b(rx7, grass);
    a.reset({0.3f, 0.6f, 0}, 0);
    b.reset({0.3f, 0.6f, 0}, 0);
    for (int i = 0; i < 120; ++i) a.step({}, kDt), b.step({}, kDt);
    for (int k = 0; k < 4; ++k) spread = std::fmax(spread, std::fabs(a.wheel(k).compression - b.wheel(k).compression));
    check(spread > 0.005f, fmt("compression differs by %.4f m on grass", spread));
}

NFSU_TEST_DATA(dynamics_drift_clutch_hold) {
    // RealDriver::Update 0x461773: im Drift DriveTrain+0x74 = Handbremse > 0.6. DriveTrain::Update 0x46db60 schickt
    // dann jeden Zustand nach 1 (offen) und lässt das Gas voll zählen (Engine+0x80 = 1): der Motor dreht frei hoch.
    // Im Straßenrennen bleibt +0x74 0.
    FlatGround ground;
    const CarInfo& rx7 = find_car_info(cars(game_dir), "RX7");
    int state[2] = {};
    float rpm[2] = {}, rpm_before[2] = {};
    for (int m = 0; m < 2; ++m) {
        const DriveMode mode = m ? DriveMode::Drift : DriveMode::Street;
        Vehicle v(upgraded(rx7, UpgradeSpec{}, mode), ground);
        v.set_mode(mode, 1);
        v.reset({0, 0, 0}, 0);
        VehicleControls c;
        c.throttle = 1;
        for (int i = 0; i < 180; ++i) v.step(c, kDt);
        rpm_before[m] = v.rpm();
        c.handbrake = 1;
        // Half a second: the limiter swings, and one look per frame can miss the top of a single swing.
        for (int i = 0; i < 30; ++i) {
            v.step(c, kDt);
            rpm[m] = std::fmax(rpm[m], v.rpm());
        }
        state[m] = v.clutch_state();
    }
    // Offen dreht der Motor bis an den Begrenzer (max - 50, 0x46cc4a).
    check(state[1] == 1 && rpm[1] > rx7.engine.max_rpm - 100.0f,
          fmt("Drift mit Handbremse: Kupplung offen (Zustand %d), %.0f -> bis %.0f U/min (Begrenzer %.0f)", state[1],
              rpm_before[1], rpm[1], rx7.engine.max_rpm - 50.0f));
    check(state[0] != 1, fmt("Straße mit Handbremse: Kupplung nicht festgehalten (Zustand %d)", state[0]));
}

NFSU_TEST(dynamics_axle_share) {
    // 0x46e020: beim Startimpuls mit CarState+0x3c8 = 1 bekommt Rad b 1 - p, mit 2 genau p (p = 0.35 mit beiden
    // Rädern am Boden, sonst 0.5); ab 3 Takten und ohne Impuls nach Drehzahl mit Sperre.
    check(std::fabs(axle_share(10, 30, true, 1) - 0.65f) < 1e-6f &&
              std::fabs(axle_share(10, 30, true, 2) - 0.35f) < 1e-6f,
          "Startimpuls 1: 0.65, 2: 0.35");
    check(std::fabs(axle_share(10, 10, false, 1) - 0.5f) < 1e-6f, "ohne Bodenkontakt p = 0.5");
    check(std::fabs(axle_share(10, 12, true, 3) - 12.0f / 22.0f) < 1e-6f &&
              std::fabs(axle_share(10, 12, true, 0) - 12.0f / 22.0f) < 1e-6f,
          "sonst nach Drehzahl");
    check(std::fabs(axle_share(30, 10, true, 0) - 0.825f) < 1e-6f &&
              std::fabs(axle_share(10, 30, true, 0) - 0.175f) < 1e-6f,
          "Sperre 1 - 0.35/2 und 0.35/2");
    check(axle_share(0, 0, true, 0) == 0.5f, "Stillstand: Hälfte");
}

NFSU_TEST_DATA(dynamics_rest_damping_switch) {
    // 0x477729: im Rennen schaltet PhysicsMover die Ruhedämpfung body+0x130 ab, sobald Gas > 0.3 (0x6cc7b4) ist, oder
    // wenn alle vier Räder aufliegen und |CarState+0x58| (vorn.z) über 0.15 (0x6b711c) liegt.
    FlatGround ground;
    Vehicle v(find_car_info(cars(game_dir), "RX7"), ground);
    VehicleControls c;
    for (int i = 0; i < 120; ++i) v.step(c, kDt);
    const bool idle = v.rest_damping();
    c.throttle = 0.29f;
    v.step(c, kDt);
    const bool low = v.rest_damping();
    c.throttle = 0.31f;
    v.step(c, kDt);
    const bool high = v.rest_damping();
    check(idle && low && !high, fmt("Ruhedämpfung im Stand %d, Gas 0.29 %d, Gas 0.31 %d", idle, low, high));
    // Am Hang (vorn.z = sin 10 Grad) mit allen Rädern am Boden auch ohne Gas aus.
    const SlopeGround slope(0.1763f);
    Vehicle h(find_car_info(cars(game_dir), "RX7"), slope);
    h.reset({0, 0, 0}, 0);
    VehicleControls none;
    none.handbrake = 1;
    for (int i = 0; i < 60; ++i) h.step(none, kDt);  // reset stellt das Auto waagrecht, erst auf den Hang sinken
    check(h.wheels_on_ground() == 4 && std::fabs(h.forward().z) > 0.15f && !h.rest_damping(),
          fmt("Hang: vorn.z %.3f, Räder %d, Ruhedämpfung %d", h.forward().z, h.wheels_on_ground(), h.rest_damping()));
}

NFSU_TEST_DATA(dynamics_benchmark) {
    // Kennzahlen zum Vergleich vor und nach Korrekturen (Karte 3474), FPU auf 24 Bit wie im Spiel. Geprüft wird nur,
    // dass die Läufe enden; die Zahlen stehen in der Ausgabe. Originallauf (Caliko06 docs/re/accel.md Abschnitt 4,
    // SKYLINE mit Gewicht 3, Fahrwerk 1, Turbo 1, Nitro 3 ungenutzt, Getriebe 3, Reifen 3, Bremsen 2):
    // 0 / 9.9 / 20.0 / 25.4 / 30.5 m/s, 60 mph nach rund 3.1 bis 3.3 s.
    const Fpu24 fpu;
    FlatGround ground;
    auto run = [&](const CarInfo& info, const char* label) {
        Vehicle v(info, ground);
        VehicleControls c;
        c.throttle = 1;
        float t60 = -1, t100 = -1, at[5] = {};
        for (int i = 1; i <= 60 * 90; ++i) {
            v.step(c, kDt);
            const float t = float(i) * kDt;
            if (t60 < 0 && v.forward_speed() >= 26.82f) t60 = t;
            if (t100 < 0 && v.forward_speed() >= 27.78f) t100 = t;
            if (i % 60 == 0 && i / 60 <= 4) at[i / 60] = v.forward_speed();
        }
        const float top = v.speed();
        Vehicle b(info, ground);  // Bremsweg 100-0 km/h aus dem Gleiten
        b.glide({0, 0, 0}, 0, 27.78f);
        VehicleControls br;
        br.brake = 1;
        float tb = 0;
        while (b.forward_speed() > 0.1f && tb < 20) b.step(br, kDt), tb += kDt;
        const float dist = std::sqrt(dot(b.position(), b.position()));
        const LineSettings line = measure_line_settings(info, 1.0f);  // Querbeschleunigung bei 35 m/s wie die Rechnung
        std::printf(
            "     %s: 0-60 mph %.2f s, 0-100 km/h %.2f s, v(1..4 s) %.1f %.1f %.1f %.1f m/s, "
            "Endtempo %.1f km/h, Bremsweg 100-0 %.1f m in %.2f s, quer %.2f m/s², Bremsen 35->17.5 %.2f m/s²\n",
            label, double(t60), double(t100), double(at[1]), double(at[2]), double(at[3]), double(at[4]),
            double(top * 3.6f), double(dist), double(tb), double(line.lateral_accel), double(line.brake_decel));
        return t60 > 0 && tb < 20;
    };
    UpgradeSpec accel;
    accel.level = {3, 1, 0, 1, 3, 0, 3, 3, 2, 0, 0};
    const CarInfo& skyline = find_car_info(cars(game_dir), "SKYLINE");
    bool ok = run(skyline, "SKYLINE Serie");
    ok = run(upgraded(skyline, accel), "SKYLINE accel.md") && ok;
    ok = run(find_car_info(cars(game_dir), "MIATA"), "MIATA Serie") && ok;
    ok = run(find_car_info(cars(game_dir), "RX7"), "RX7 Serie") && ok;
    check(ok, "Messläufe beendet");
}
