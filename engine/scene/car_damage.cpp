#include "scene/car_damage.h"

#include <algorithm>
#include <string_view>

#include "core/hash.h"

namespace nfsu {
namespace {

constexpr float kDamagePerImpulse = 0.013f;  // 0x7000cc
constexpr float kSmallestHit = 0.05f;        // 0x6b5adc
constexpr float kNeighbourShare = 0.5f;      // 0x6b5ad8, once more for each sector further away
constexpr int kNeighbours = 4;               // on each side
constexpr float kBreakingHit = 0.2f;         // 0x6b5ae0: a weaker one never takes a part to its next stage
constexpr float kFullLevel = 128.0f;         // 0x6cc7c4
constexpr int kSideSectors = 8;              // 0x6cc7c0

constexpr std::string_view kMarkerNames[kBreakableParts] = {
    "LEFT_SIDE_MIRROR", "RIGHT_SIDE_MIRROR",  "REAR_LICENSE_PLATE", "LEFT_HEADLIGHT", "RIGHT_HEADLIGHT",
    "LEFT_BRAKELIGHT",  "RIGHT_BRAKELIGHT",   "FRONT_WINDOW",       "REAR_WINDOW",    "LEFT_FRONT_WINDOW",
    "LEFT_REAR_WINDOW", "RIGHT_FRONT_WINDOW", "RIGHT_REAR_WINDOW"};

// Level of the sector from which stage 1, 2 and 3 show (0x6f0404).
using Thresholds = std::array<float, 3>;
Thresholds thresholds(size_t part) {
    switch (static_cast<BreakablePart>(part)) {
        case BreakablePart::HeadlightLeft:
        case BreakablePart::HeadlightRight:
            return {0.25f, 0.35f, 0.5f};
        case BreakablePart::BrakelightLeft:
        case BreakablePart::BrakelightRight:
            return {0.25f, 0.45f, 0.65f};
        default:
            return {0.25f, 0.5f, 0.75f};
    }
}

constexpr float kGlassStrength[4] = {0, 0.1f, 0.4f, 1.0f};  // 0x6f061c, by stage

float share(float value, float low, float high) {
    return high > low ? (value - low) / (high - low) : 0.0f;
}

int side_cell(float share_of_side) {
    return static_cast<int>(std::clamp(share_of_side * kSideSectors, 0.0f, kSideSectors - 1.0f));
}

}  // namespace

std::optional<BreakablePart> breakable_part(uint32_t marker_hash) {
    for (size_t i = 0; i < kBreakableParts; ++i)
        if (string_hash(kMarkerNames[i]) == marker_hash) return static_cast<BreakablePart>(i);
    return std::nullopt;
}

CarDamage::CarDamage(const BreakablePlaces& places) : places_(places) {
    for (size_t i = 0; i < kBreakableParts; ++i) {
        const std::optional<Vec3>& place = places.parts[i];
        part_sector_[i] = place ? sector(*place) : -1;
    }
}

int CarDamage::sector(Vec3 point) const {
    // The two diagonals of the box part front, right, rear and left.
    const float forward = share(point.x, places_.bounds_min.x, places_.bounds_max.x);
    const float left = share(point.y, places_.bounds_min.y, places_.bounds_max.y);
    const bool front_or_right = forward > left;
    const bool front_or_left = forward > 1.0f - left;
    if (front_or_right) return front_or_left ? 8 - side_cell(left) : 16 - side_cell(forward);
    return front_or_left ? 24 + side_cell(forward) : 16 + side_cell(left);
}

void CarDamage::hit(Vec3 point, float impulse) {
    const float amount = impulse * kDamagePerImpulse;
    if (!enabled_ || amount < kSmallestHit) return;
    const int middle = sector(point);
    add(middle, amount, amount);
    float part = amount;
    for (int i = 1; i <= kNeighbours; ++i) {
        part *= kNeighbourShare;
        add((middle + i) % kSectors, part, amount);
        add((middle - i + kSectors) % kSectors, part, amount);
    }
}

void CarDamage::break_all() {
    level_.fill(static_cast<uint8_t>(kFullLevel));
}

void CarDamage::repair() {
    if (!totaled_) level_.fill(0);
}

// 0x58da60
void CarDamage::add(int sector, float amount, float hit_amount) {
    uint8_t& level = level_.at(static_cast<size_t>(sector));
    const uint8_t before = level;
    const DamageStages stages_before = stages();
    level = static_cast<uint8_t>((std::min)(static_cast<float>(before) + amount * kFullLevel, kFullLevel));
    if (hit_amount < kBreakingHit && stages() != stages_before) level = before;
}

// 0x58d9e0
DamageStages CarDamage::stages() const {
    DamageStages out;
    for (size_t i = 0; i < kBreakableParts; ++i) {
        if (part_sector_[i] < 0) continue;
        const float level = static_cast<float>(level_.at(static_cast<size_t>(part_sector_[i]))) / kFullLevel;
        for (const float threshold : thresholds(i))
            if (level >= threshold) ++out.parts[i];
    }
    return out;
}

std::vector<BrokenPart> CarDamage::show() {
    if (!totaled_) return {};
    const DamageStages now = enabled_ ? stages() : DamageStages{};
    std::vector<BrokenPart> broken;
    for (size_t i = 0; i < kBreakableParts; ++i) {
        const std::optional<Vec3>& place = places_.parts[i];
        const uint8_t stage = now.parts[i];
        if (place && stage > 0 && stage != shown_.parts[i])
            broken.push_back({static_cast<BreakablePart>(i), *place, kGlassStrength[stage]});
    }
    shown_ = now;
    return broken;
}

}  // namespace nfsu
