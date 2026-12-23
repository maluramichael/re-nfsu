// Drag: Schaltregeln (physics/drag_shift) und Antrieb (physics/vehicle) gegen docs/module-drag.md.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "physics/car_info.h"
#include "physics/drag_shift.h"
#include "physics/vehicle.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

std::string num(float v) {
    return std::to_string(v);
}

// Hält die Drehzahl an der Startlinie bei target (P-I-Regler auf das Gas).
float hold_rpm(float rpm, float target, float& integral) {
    const float e = (target - rpm) / 800.0f;
    integral = std::clamp(integral + e * kDt * 3.0f, 0.0f, 1.0f);
    return std::clamp(integral + e, 0.0f, 1.0f);
}

struct Launch {
    float quality = 0;   // Güte beim Start
    float distance = 0;  // m nach 3 s
    float heat_at_line = 0;
};

// 3 s an der Linie auf up_rpm[1] + offset drehen, dann 3 s Vollgas im ersten Gang.
Launch launch(const CarInfo& info, float offset) {
    FlatGround ground;
    Vehicle v(info, ground);
    v.set_mode(DriveMode::Drag, 2);
    v.reset({0, 0, 0}, 0);
    v.set_start_line(true);
    VehicleControls c;
    c.automatic = false;
    float integral = 0.3f;
    for (int i = 0; i < 180; ++i) {
        c.throttle = hold_rpm(v.rpm(), v.shift_up_rpm(0) + offset, integral);
        v.step(c, kDt);
    }
    Launch r;
    r.heat_at_line = v.engine_heat();
    check(v.gear() == 0 && v.speed() < 0.5f, info.name + ": an der Linie Leerlauf, steht (" + num(v.speed()) + " m/s)");
    const Vec3 from = v.position();
    v.set_start_line(false);
    c.throttle = 1;
    for (int i = 0; i < 180; ++i) {
        v.step(c, kDt);
        if (i == 0) r.quality = v.shift_quality();
    }
    check(v.gear() == 1, info.name + ": nach Grün im ersten Gang");
    const Vec3 moved = v.position() - from;
    r.distance = std::sqrt(dot(moved, moved));
    return r;
}

const std::vector<CarInfo>& cars(const std::string& game_dir) {
    static const std::vector<CarInfo> c = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    return c;
}

}  // namespace

NFSU_TEST(drag_shift_rules) {
    // 0x46e940 mit u = 7000, W = 400: 1.0 bis u + 20, 0.85 bis u - 190, 0.5 bis u - 380, darunter 0, darüber -1.
    const float u = 7000, w = 400;
    check(drag::shift_quality(7010, u, w) == 1.0f && drag::shift_quality(7030, u, w) == -1.0f,
          "knapp über: 1, zu spät: -1");
    check(drag::shift_quality(6820, u, w) == 0.85f && drag::shift_quality(6800, u, w) == 0.5f, "gut 0.85, früh 0.5");
    check(drag::shift_quality(6610, u, w) == 0.0f, "viel zu früh: 0");
    check(drag::shift_message(0.85f) == drag::kPerfectShiftLabel &&
              drag::shift_message(0.5f) == drag::kGoodShiftLabel && drag::shift_message(0) == drag::kShortShiftLabel &&
              drag::shift_message(-1) == drag::kOverRevLabel,
          "Meldungen: über 0.5 perfekt, 0.5 gut, 0 kurz, -1 überdreht");
    check(drag::shift_light(6000, u, w) == drag::ShiftLight::Approach &&
              drag::shift_light(4000, u, w) == drag::ShiftLight::Base &&
              drag::shift_light(6900, u, w) == drag::ShiftLight::Shift &&
              drag::shift_light(7100, u, w) == drag::ShiftLight::TooLate,
          "Schaltlicht: Grund, Anlauf, grün, rot");
    // Tabelle 0x6fff60 (Klasse x Spielgang): Eckwerte, leere Spalten R und ab dem 7. Gang.
    check(drag::shift_window(0, 1) == 560 && drag::shift_window(0, 2) == 360 && drag::shift_window(1, 3) == 230 &&
              drag::shift_window(2, 4) == 250 && drag::shift_window(3, 1) == 1100 && drag::shift_window(3, 6) == 230,
          "Fenster aus 0x6fff60");
    float sum = 0;
    for (int k = 0; k < 4; ++k)
        for (int g = 0; g < 9; ++g) sum += drag::shift_window(k, g);
    check(
        sum == 8730 && drag::shift_window(0, 0) == 0 && drag::shift_window(3, 8) == 0 && drag::shift_window(0, 9) == 0,
        "36 Werte, Summe " + num(sum));

    // Motorhitze: ab der Redline 0.35 je s, 0.95 nach 2.71 s, 1 s darüber ist der Motor kaputt.
    drag::EngineHeat h;
    float now = 0, hot = 0, blown = 0;
    while (!h.blown && now < 10) {
        now += kDt;
        drag::update_heat(h, now, 7500, 7500, false);
        if (hot == 0 && h.heat >= 0.95f) hot = now;
        if (h.blown) blown = now;
    }
    check(std::fabs(hot - 2.71f) < 0.05f && std::fabs(blown - hot - 1.0f) < 0.05f,
          "Hitze 0.95 nach " + num(hot) + " s, Motorschaden nach " + num(blown) + " s");
    drag::EngineHeat c;
    c.heat = 0.5f;
    drag::update_heat(c, 2.0f, 3000, 7500, false);
    check(std::fabs(c.heat - 0.3f) < 1e-4f, "Abkühlen 0.1 je s");
    drag::update_heat(c, 5.0f, 9000, 7500, true);
    check(std::fabs(c.heat - 0.3f) < 1e-4f, "Hitzeuhr steht vor Grün");
    check(drag::heat_torque_scale(0.7f) == 1.0f && std::fabs(drag::heat_torque_scale(0.7001f) - 0.909f) < 0.002f &&
              drag::heat_torque_scale(1.0f) < 1e-5f && drag::heat_torque_scale(1.5f) == 0.0f,
          "Moment: ab 0.7 auf 0.909, bei 1.0 auf 0");
    check(drag::boost_scale(1, 0) == 3.0f && drag::boost_scale(0.5f, 0.25f) == 1.5f &&
              drag::boost_scale(1, 0.5f) == 1.0f && drag::boost_scale(-1, 0) == 1.0f,
          "Schub 1 + 2q, linear über 0.5 s");
}

NFSU_TEST_DATA(drag_launch) {
    for (const char* name : {"RX7", "GOLF"}) {
        const CarInfo& info = find_car_info(cars(game_dir), name);
        FlatGround ground;
        const Vehicle probe(info, ground);
        const float u = probe.shift_up_rpm(0);
        const float w = drag::shift_window(probe.performance_class(), 1);
        const Launch good = launch(info, -0.2f * w), bad = launch(info, -3.0f * w);
        std::printf("     %s Start: u %.0f W %.0f, gut q %.2f %.1f m, kurz q %.2f %.1f m\n", name, u, w, good.quality,
                    good.distance, bad.quality, bad.distance);
        check(good.quality == 0.85f && bad.quality == 0.0f, std::string(name) + ": Startdrehzahl wird bewertet");
        check(good.distance > bad.distance, std::string(name) + ": der gute Start ist schneller");
        check(good.heat_at_line == 0, std::string(name) + ": keine Hitze an der Linie");
    }
}

NFSU_TEST_DATA(drag_manual_shift) {
    const CarInfo& info = find_car_info(cars(game_dir), "RX7");
    // Fährt mit Handschaltung und schaltet im ersten Gang bei u1 + offset (in Fenstern).
    auto run = [&](float offset, float& quality, int& gear) {
        FlatGround ground;
        Vehicle v(info, ground);
        v.set_mode(DriveMode::Drag, 2);
        v.reset({0, 0, 0}, 0);
        v.set_start_line(true);
        VehicleControls c;
        c.automatic = false;
        c.throttle = 1;
        v.step(c, kDt);
        v.set_start_line(false);
        const float target = v.shift_up_rpm(1);
        const float w = drag::shift_window(v.performance_class(), 2);
        bool shifted = false;
        quality = -2;
        for (int i = 0; i < 600 && quality < -1.5f; ++i) {
            c.shift = 0;
            if (!shifted && v.gear() == 1 && !v.shifting() && v.rpm() >= target + offset * w)
                c.shift = 1, shifted = true;
            v.step(c, kDt);
            if (shifted) quality = v.shift_quality();
        }
        for (int i = 0; i < 60; ++i) c.shift = 0, v.step(c, kDt);
        gear = v.gear();
    };
    float q = 0;
    int gear = 0;
    run(-0.4f, q, gear);
    check(q == 0.85f && gear == 2, "kurz vor u: 0.85, Gang " + std::to_string(gear));
    run(-0.8f, q, gear);
    check(q == 0.5f, "früh: 0.5 (" + num(q) + ")");
    run(-2.0f, q, gear);
    check(q == 0.0f, "viel zu früh: 0 (" + num(q) + ")");
    run(0.5f, q, gear);
    check(q == -1.0f, "zu spät: -1 (" + num(q) + ")");
}

NFSU_TEST_DATA(drag_engine_blows) {
    // Erster Gang, nie schalten: der Motor läuft in den Begrenzer, wird heiß und geht kaputt.
    const CarInfo& info = find_car_info(cars(game_dir), "RX7");
    FlatGround ground;
    for (const DriveMode mode : {DriveMode::Drag, DriveMode::Street}) {
        Vehicle v(info, ground);
        v.set_mode(mode, 2);
        v.reset({0, 0, 0}, 0);
        VehicleControls c;
        c.automatic = false;
        c.throttle = 1;
        c.shift = 1;
        float blown_at = 0, peak = 0, max_rpm = 0;
        for (int i = 0; i < 60 * 30; ++i) {
            v.step(c, kDt);
            c.shift = 0;
            peak = std::max(peak, v.engine_heat());
            max_rpm = std::max(max_rpm, v.rpm());
            if (v.engine_blown() && blown_at == 0) blown_at = float(i) * kDt;
        }
        std::printf(
            "     RX7 erster Gang: höchste Drehzahl %.0f (Redline %.0f, Begrenzer %.0f), Hitze %.2f, Schaden nach %.1f "
            "s\n",
            max_rpm, info.engine.redline_rpm, info.engine.max_rpm, peak, blown_at);
        if (mode == DriveMode::Drag)
            check(blown_at > 3.0f && peak >= 0.95f, "Drag: Motorschaden im ersten Gang");
        else
            check(blown_at == 0 && peak == 0, "Straße: keine Motorhitze");
    }
}
