// The bars for acceleration, top speed and handling (physics/car_performance.h, frontend/performance_bars.h).
#include <cmath>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "frontend/performance_bars.h"
#include "physics/car_performance.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

bool matches(const CarPerformance& p, const CarPerformance& want) {
    return std::fabs(p.acceleration - want.acceleration) < 0.002f && std::fabs(p.top_speed - want.top_speed) < 0.002f &&
           std::fabs(p.handling - want.handling) < 0.002f;
}

std::string text_of(const CarPerformance& p) {
    return std::to_string(p.acceleration) + " " + std::to_string(p.top_speed) + " " + std::to_string(p.handling);
}

float width_of(const PackagePlayer& p, const char* name) {
    return p.state(size_t(find_named(p, name))).data.f(data_offset::Size);
}

float left_of(const PackagePlayer& p, const char* name) {
    return p.state(size_t(find_named(p, name))).data.f(data_offset::Position) - width_of(p, name) / 2;
}

}  // namespace

NFSU_TEST(performance_bar_fields) {
    check(bar_fields(0.03f).bright == 0 && bar_fields(0.03f).dim == 10, "slowest car: ten dim fields only");
    check(bar_fields(0.5f).bright == 6 && bar_fields(0.5f).dim == 10, "half: six bright fields");
    check(bar_fields(0.95f).bright == 11 && bar_fields(0.95f).dim == 11, "from 0.835 on the dim fields follow");
    check(bar_fields(1.0f).bright == 12 && bar_fields(1.0f).dim == 12, "full bar: twelve");
}

NFSU_TEST_DATA(car_performance_values) {
    const std::vector<CarInfo> cars = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const PerformanceLimits limits = performance_limits(cars);
    // Limits worked out from the car data (31.25 is the softest suspension, 0.92925 t the lightest car).
    check(std::fabs(limits.stiffness.low - 31.25f) < 0.01f && std::fabs(limits.mass.low - 0.92925f) < 0.0001f &&
              limits.nitrous.low == 0,
          "limits of the car data");

    const CarInfo& golf = find_car_info(cars, "GOLF");
    const CarInfo& skyline = find_car_info(cars, "SKYLINE");
    const CarPerformance stock = car_performance(golf, {}, limits);
    const CarPerformance tuned = car_performance(golf, UpgradeSpec::all(3), limits);
    check(matches(stock, {0.030f, 0.042f, 0.233f}), "GOLF without parts: " + text_of(stock));
    check(matches(tuned, {0.765f, 0.996f, 0.768f}), "GOLF with level 3: " + text_of(tuned));
    const CarPerformance fast = car_performance(skyline, {}, limits);
    check(matches(fast, {0.253f, 0.574f, 0.320f}), "SKYLINE without parts: " + text_of(fast));

    bool inside = true;
    for (const CarInfo& c : cars) {
        if (!c.tuner) continue;
        for (int level = 0; level <= 3; ++level) {
            const CarPerformance p = car_performance(c, UpgradeSpec::all(level), limits);
            for (const float v : {p.acceleration, p.top_speed, p.handling}) inside = inside && v >= 0.03f && v <= 1.0f;
        }
    }
    check(inside, "all cars and levels stay between 0.03 and 1");
}

// The bars of GarageMain.fng below the car selection: length by value, the left end stays, no markers.
NFSU_TEST_DATA(garage_performance_bars) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.update(3000);
    for (const MenuKey k : {MenuKey::Accept, MenuKey::Accept}) {
        flow.press(k);
        flow.update(16);
    }
    if (flow.screen() != Screen::CarSelect || !flow.background()) return check(false, "car selection is open");
    const CarRatings ratings = CarRatings::load(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const std::string first = flow.car();
    const float left = left_of(*flow.background(), "HANDLING_BAR_P1");
    const float width = width_of(*flow.background(), "HANDLING_BAR_P1");
    check(std::fabs(width - 120 * ratings.performance(first, {}).handling) < 0.01f, first + ": length by value");
    check(!flow.background()->state(size_t(find_named(*flow.background(), "HandlingHypo_P1"))).visible, "no marker");
    flow.press(MenuKey::Right);
    flow.update(16);
    check(flow.car() != first && width_of(*flow.background(), "HANDLING_BAR_P1") != width, "another car, another bar");
    check(std::fabs(left_of(*flow.background(), "HANDLING_BAR_P1") - left) < 0.01f, "the left end stays");
}
