#pragma once
// Which of its performance parts a car should carry (NFS-6534). The opponents of the career are tuned to the player's
// rating, but the speed they aim at comes from the player's performance class (0x44baf0): just above the limit of a
// class they drive 4 to 7 % faster laps against nearly the same car. A few parts less put it at the top of the class
// below.
#include <optional>

#include "physics/car_info.h"

namespace nfsu::autopilot {

// The strongest set out of the fitted parts that stays in the next slower class. nullopt: it is in the slowest one.
[[nodiscard]] std::optional<UpgradeSpec> one_class_lower(const CarInfo& stock, const UpgradeSpec& fitted);

}  // namespace nfsu::autopilot
