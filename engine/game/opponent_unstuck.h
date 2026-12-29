#pragma once
// When an opponent backs out of a place where it is stuck, and when it is free again (Speed.exe 1.4: AIActionGetUnstuck
// 0x451b00, 0x4519f0, 0x451dc0, 0x451f10). How it takes turns with the other actions stands in game/opponent_actions.h.
#include <array>
#include <cstddef>

#include "game/opponent_ways.h"

namespace nfsu {

inline constexpr float kReverseSpeed = -15.0f;  // m/s, what it wants while it backs out (0x6b7674)

// 0x451b00, without the time since the last start.
[[nodiscard]] bool is_stuck(const ActionInput& in);
// 0x451dc0: nothing in front of it any more, and it points along its way.
[[nodiscard]] bool is_free(const ActionInput& in);
// 0x451f10: it hits something behind it or backs off the road.
[[nodiscard]] bool cannot_back_out(const ActionInput& in);

// The mean speed along the road over the last 7.5 s, from samples 1.5 s apart (driver +0x4dc, 0x462430).
class LongRest {
public:
    void update(const ActionInput& in);
    // How long the opponent backs out at least (0x462ae0): longer when it has been standing beside the road.
    [[nodiscard]] double reverse_seconds(const OpponentBody& own) const;

private:
    std::array<float, 5> samples_{};
    size_t count_ = 0;
    double next_ = 0;  // race time
};

}  // namespace nfsu
