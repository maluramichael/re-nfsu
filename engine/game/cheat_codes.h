#pragma once
// Cheat codes of the PC version (Speed.exe 1.4, object at 0x73765c, table at 0x706918): which code was typed and what
// it opens. A code holds for every profile until the program ends, nothing of it is saved. Who reads the characters and
// what each kind changes: docs/frontend/autowahl.md, "Cheat codes".
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace nfsu {

class CheatCodes {
public:
    static constexpr size_t kCount = 33;

    // One typed character. Returns the code that it completes. Capitals count, Enter is not needed (0x59e3b0).
    std::optional<std::string_view> type(char c);
    // The beginning of a code does not survive the way to another screen (0x4b2c30).
    void forget_typed() { typed_.clear(); }

    // Place of the car in the car table (CarTypeInfo::index).
    [[nodiscard]] bool car(int type) const;
    // Hash of the preset of a ready-made car.
    [[nodiscard]] bool ready_made_car(uint32_t preset) const;
    // Exactly this level, a code for level 2 does not open level 1 (0x59e5c0, 0x59e5f0).
    [[nodiscard]] bool visual_level(int level) const;
    [[nodiscard]] bool performance_level(int level) const;
    // Mask of modes of a track (TrackInfo::mode_mask). The kind of the track counts, not the mode chosen (0x59e510).
    [[nodiscard]] bool track(uint32_t mode_mask) const;
    // Every car drives with the physics of a drift race, in all modes but drag.
    [[nodiscard]] bool drift_physics() const { return drift_physics_; }
    // A race between games does it (0x43b900); afterwards the code has to be typed again.
    void end_drift_physics() { drift_physics_ = false; }

private:
    std::string typed_;
    std::bitset<kCount> active_;
    bool drift_physics_ = false;
};

}  // namespace nfsu
