#pragma once
// Precision of the x87 unit of a thread. Direct3D sets it to 24 bits in the thread that creates the device, a new
// thread starts with the default of the runtime (53 bits) and rounds differently: a race computed there is not the race
// of the main thread (docs/race/same-on-all-platforms.md).
#ifdef _WIN32
#include <float.h>
#endif

namespace nfsu {

#ifdef _WIN32

using FloatPrecision = unsigned int;

[[nodiscard]] inline FloatPrecision float_precision() {
    unsigned int now = 0;
    _controlfp_s(&now, 0, 0);
    return now & _MCW_PC;
}

inline void set_float_precision(FloatPrecision precision) {
    unsigned int now = 0;
    _controlfp_s(&now, precision, _MCW_PC);
}

#else

// The other systems compute float in single precision in every thread.
struct FloatPrecision {
    bool operator==(const FloatPrecision&) const { return true; }
};

[[nodiscard]] inline FloatPrecision float_precision() {
    return {};
}

inline void set_float_precision(FloatPrecision) {}

#endif

}  // namespace nfsu
