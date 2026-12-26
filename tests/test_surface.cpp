// Belagtabelle (physics/surface_table, Speed.exe 0x6ef2f0) und ihre Wirkung in der Fahrphysik.
#include <cmath>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "physics/car_info.h"
#include "physics/surface_noise.h"
#include "physics/surface_table.h"
#include "physics/vehicle.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

// Ebene mit einem Belag.
class SurfaceGround final : public GroundSource {
public:
    explicit SurfaceGround(int surface) : surface_(uint8_t(surface)) {}
    bool query(const Vec3&, GroundHit& out) const override {
        out = GroundHit{0, {0, 0, 1}, false, surface_};
        return true;
    }

private:
    uint8_t surface_;
};

struct Run {
    float front_lag = 0;  // Schlupf eines Vorderrads beim Ausrollen, aufsummiert (r * omega - v, m/s)
    float brake = 0;      // Bremsweg aus 30 m/s
};

// Jedes Auto fährt auf seinem Belag an und bremst ab demselben Tempo.
Run drive(const CarInfo& info, int surface) {
    const SurfaceGround ground(surface);
    Run out;
    for (const bool braking : {false, true}) {
        Vehicle v(info, ground);
        v.reset({0, 0, 0}, 0);
        VehicleControls c;
        c.throttle = 1;
        if (braking) {
            for (int i = 0; i < 1200 && v.forward_speed() < 30; ++i) v.step(c, kDt);
            c.throttle = 0;
            c.brake = 1;
            const float from = v.position().x;
            for (int i = 0; i < 600 && v.forward_speed() >= 5; ++i) v.step(c, kDt);
            out.brake = v.position().x - from;
        } else {
            for (int i = 0; i < 180; ++i) v.step(c, kDt);
            c.throttle = 0;
            // Die Vorderräder des Hecktrieblers rollen frei mit: mehr Widerstand lässt sie weiter nachhängen.
            for (int i = 0; i < 180; ++i) {
                v.step(c, kDt);
                for (int k = 0; k < 4; ++k)
                    if (v.wheel(k).front) out.front_lag += v.wheel(k).slip_speed;
            }
        }
    }
    return out;
}

}  // namespace

NFSU_TEST(surface_table) {
    check(surface_grip(0).grip == 1 && surface_grip(0).slide == 1 && surface_grip(0).rolling == 1, "Asphalt 1 / 1 / 1");
    check(surface_grip(8).grip == 0.97f && surface_grip(8).slide == 0.957875f && surface_grip(8).rolling == 1,
          "Belag 8: 0.97 / 0.957875 / 1");
    check(surface_grip(14).grip == 0.96f && surface_grip(14).slide == 0.948f && surface_grip(14).rolling == 1.5f,
          "Belag 14: 0.96 / 0.948 / 1.5");
    check(surface_grip(28).grip == 0.99f && surface_grip(28).slide == 0.9813f, "letzte Zeile 28");
    check(surface_grip(29).grip == 1 && surface_grip(-1).rolling == 1, "außerhalb wie Asphalt");
    check(surface_noise(0, 12.3f, -4.5f) == 0.0f && surface_noise(22, 12.3f, -4.5f) == 0.0f &&
              surface_noise(14, 12.3f, -4.5f) == surface_noise(14, 12.3f, -4.5f) &&
              std::fabs(surface_noise(14, 12.3f, -4.5f)) <= 0.05f,
          "Fahrbahnrauschen: glatte Beläge 0, Belag 14 deterministisch und begrenzt");
    check(std::fabs(surface_noise(14, 3.7f, 2.1f)) > 1e-4f && std::fabs(surface_noise(14, 3.7f, 2.1f)) <= 0.05f,
          "Fahrbahnrauschen: Belag 14 bei (3.7, 2.1) ungleich 0 und begrenzt");
    float grip = 0, slide = 0, rolling = 0;
    for (int s = 0; s < kSurfaceCount; ++s) {
        grip += surface_grip(s).grip;
        slide += surface_grip(s).slide;
        rolling += surface_grip(s).rolling;
    }
    check(
        std::fabs(grip - 28.77f) < 1e-3f && std::fabs(slide - 28.654075f) < 1e-3f && std::fabs(rolling - 29.7f) < 1e-3f,
        "Spaltensummen " + std::to_string(grip) + " / " + std::to_string(slide) + " / " + std::to_string(rolling));
}

NFSU_TEST_DATA(surface_physics) {
    const std::vector<CarInfo> all = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const CarInfo& rx7 = find_car_info(all, "RX7");
    const Run road = drive(rx7, 0), loose = drive(rx7, 14), drag = drive(rx7, 11);
    check(loose.brake > road.brake,
          "Belag 14 bremst länger: " + std::to_string(loose.brake) + " gegen " + std::to_string(road.brake) + " m");
    // Belag 11 unterscheidet sich von Asphalt nur im Rollwiderstand.
    check(drag.front_lag < road.front_lag, "Rollwiderstand bremst das Rad: Schlupf " + std::to_string(drag.front_lag) +
                                               " gegen " + std::to_string(road.front_lag));
}
