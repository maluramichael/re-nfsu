#include "frontend/performance_bars.h"

#include <algorithm>
#include <array>
#include <string>

#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

constexpr float kFieldsPerValue = 12.05f;  // 0x6ccc54
constexpr float kDimFrom = 0.835f;         // 0x6ccc50: ten dim fields at least

struct GarageBar {
    const char* bar;
    const char* marker;
    float CarPerformance::* value;
};
constexpr std::array<GarageBar, 3> kGarageBars{{
    {"ACCEL_BAR_P1", "AccelHypo_P1", &CarPerformance::acceleration},
    {"TOP_SPEED_BAR_P1", "TopSpeedHypo_P1", &CarPerformance::top_speed},
    {"HANDLING_BAR_P1", "HandlingHypo_P1", &CarPerformance::handling},
}};

int fields(float value) {
    return std::min(int(value * kFieldsPerValue), kBarFields);
}

struct Placement {
    float x = 0, y = 0, width = 0, height = 0;
    int alpha = 0;
};

// Where the package puts an object, whatever the screen did to it since.
Placement package_placement(const PackagePlayer& player, int object) {
    const ObjectData& d = player.package().objects[size_t(object)].data;
    return {d.f(data_offset::Position), d.f(data_offset::Position + 1), d.f(data_offset::Size),
            d.f(data_offset::Size + 1), int(d.d[data_offset::Color + 3])};
}

}  // namespace

BarFields bar_fields(float value) {
    return {fields(value), fields(std::max(value, kDimFrom))};
}

void show_stat_fields(PackagePlayer& page, const CarPerformance& car) {
    for (size_t bar = 0; bar < kGarageBars.size(); ++bar) {
        const BarFields shown = bar_fields(car.*kGarageBars[bar].value);
        const std::string name = "Bar" + std::to_string(bar + 1);
        for (int i = 1; i <= kBarFields; ++i) {
            show_named(page, name + "_Top_b" + std::to_string(i), i <= shown.bright);
            show_named(page, name + "_Bottom_b" + std::to_string(i), i <= shown.dim);
        }
    }
}

void show_garage_bars(PackagePlayer& garage, const CarPerformance& car, const CarPerformance* preview) {
    for (const GarageBar& b : kGarageBars) {
        const int bar = find_named(garage, b.bar), marker = find_named(garage, b.marker);
        if (bar < 0 || marker < 0) continue;
        const Placement full = package_placement(garage, bar);
        const float left = full.x - full.width / 2;
        const float width = full.width * (car.*b.value);
        garage.place(bar, left + width / 2, full.y, width, full.height, full.alpha);
        garage.set_visible(marker, preview != nullptr);
        if (!preview) continue;
        const Placement arrow = package_placement(garage, marker);
        garage.place(marker, left + full.width * (preview->*b.value), arrow.y, arrow.width, arrow.height, arrow.alpha);
    }
}

}  // namespace nfsu::frontend
