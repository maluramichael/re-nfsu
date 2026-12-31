#include "autopilot/car_setup.h"

#include "physics/ride_rating.h"

namespace nfsu::autopilot {
namespace {

constexpr int kSlowestClass = 3;
constexpr size_t kPaths = 9;  // performance paths of the shop

// Adds the level that brings the rating closest to the top of the class. False: nothing more fits.
bool add_level(const CarInfo& stock, const UpgradeSpec& fitted, int car_class, UpgradeSpec& spec) {
    std::optional<size_t> best;
    float best_rating = 0;
    for (size_t path = 0; path < kPaths; ++path) {
        if (spec.level[path] >= fitted.level[path]) continue;
        UpgradeSpec more = spec;
        ++more.level[path];
        const RideRating rating = ride_rating(stock, more);
        if (rating.car_class >= car_class && rating.value > best_rating) best_rating = rating.value, best = path;
    }
    if (!best) return false;
    ++spec.level[*best];
    return true;
}

}  // namespace

std::optional<UpgradeSpec> one_class_lower(const CarInfo& stock, const UpgradeSpec& fitted) {
    const int lower = ride_rating(stock, fitted).car_class + 1;
    if (lower > kSlowestClass) return std::nullopt;
    UpgradeSpec spec = fitted;
    spec.level.fill(0);
    if (ride_rating(stock, spec).car_class < lower) return std::nullopt;  // too strong even without parts
    while (add_level(stock, fitted, lower, spec)) {
    }
    return spec;
}

}  // namespace nfsu::autopilot
