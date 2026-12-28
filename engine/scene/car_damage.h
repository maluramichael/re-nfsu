#pragma once
// What a crash does to the looks of a car in a drag race (object of 0x58d750 at car+0x868 of Speed.exe 1.4 US): the
// outline of the car has 32 sectors that take the hits, and a part breaks with the sector it sits in. It never changes
// how the car drives. Specification: docs/module-drag.md, "Damage".
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/math.h"

namespace nfsu {

// Order of the table 0x6f0404. Its front plate and radiator are left out: no car has a marker for the plate, and the
// radiator only starts an effect that is not in the game files.
enum class BreakablePart : uint8_t {
    MirrorLeft,
    MirrorRight,
    PlateRear,
    HeadlightLeft,
    HeadlightRight,
    BrakelightLeft,
    BrakelightRight,
    WindowFront,
    WindowRear,
    WindowLeftFront,
    WindowLeftRear,
    WindowRightFront,
    WindowRightRear,
};
constexpr size_t kBreakableParts = 13;

// Part whose marker in the solids has this name hash.
std::optional<BreakablePart> breakable_part(uint32_t marker_hash);

// Where the parts sit on a car, and the box around it. In car space.
struct BreakablePlaces {
    Vec3 bounds_min, bounds_max;
    std::array<std::optional<Vec3>, kBreakableParts> parts;  // empty: this car has no such marker, it never breaks
};

// Stage of every part, 0 whole .. 3.
struct DamageStages {
    std::array<uint8_t, kBreakableParts> parts{};

    int of(BreakablePart part) const { return parts.at(static_cast<size_t>(part)); }
    // Mirrors and plates are gone from stage 2 on (0x56f508, 0x56f8be).
    bool lost(BreakablePart part) const { return of(part) > 1; }
    bool operator==(const DamageStages& o) const { return parts == o.parts; }
    bool operator!=(const DamageStages& o) const { return parts != o.parts; }
};

struct BrokenPart {
    BreakablePart part = BreakablePart::MirrorLeft;
    Vec3 place;          // car space
    float strength = 0;  // of the flying glass, 0..1
};

class CarDamage {
public:
    static constexpr int kSectors = 32;

    explicit CarDamage(const BreakablePlaces& places);

    // The row "Damage" of the pause menu [0x78a336]. Off: hits leave no trace and everything looks whole.
    void set_enabled(bool enabled) { enabled_ = enabled; }

    // 0x58d420: sector of a point, 1..8 front from left to right, 9..16 right side to the rear, 16..23 rear from right
    // to left, 24..31 left side to the front.
    int sector(Vec3 point) const;
    // 0x46a370 -> 0x58d930: a hit at this point of the car (car space).
    void hit(Vec3 point, float impulse);
    // 0x465e1d: the car is totaled. Only from here on its damage shows.
    void total() { totaled_ = true; }
    // 0x58dbe0: every part breaks, also with the option off.
    void break_all();
    // 0x42ddc0 -> 0x58dc10: a car that is put back on the road is whole again, a totaled one is not.
    void repair();

    // 0x58db20: takes over what is broken by now. Returns the parts that show another stage than before.
    std::vector<BrokenPart> show();
    const DamageStages& shown() const { return shown_; }

private:
    void add(int sector, float amount, float hit_amount);
    DamageStages stages() const;

    BreakablePlaces places_;
    std::array<int, kBreakableParts> part_sector_{};  // -1 without a marker
    std::array<uint8_t, kSectors> level_{};           // 0..kFullLevel
    DamageStages shown_;
    bool enabled_ = true;
    bool totaled_ = false;
};

}  // namespace nfsu
