#pragma once
// Race times as text, in the way the original writes them in each language (Speed.exe 1.4, 0x586580 and 0x586090).
#include <cstdint>
#include <string>

namespace nfsu {

constexpr int32_t kTicksPerSecond = 4000;    // 0x6cc9fc, 1 / 0x6cca38
constexpr int32_t kUnsetTicks = 0x7fffffff;  // a time not driven yet, for example the best lap (0x4333f1)

// What stands between minutes, seconds and hundredths. The original has no setting for it: the jump tables of 0x586090
// go by the number of the language (0x6ee6f0, names at 0x6ee650).
enum class TimeStyle {
    Points,  // 1:29.88
    Colons,  // 1:29:88
    Quotes,  // 1'29"88
};

// Whole ticks of a time in seconds, the rest is cut off.
[[nodiscard]] int32_t race_ticks(double seconds);

constexpr uint32_t kTimeMinus = 1;
constexpr uint32_t kTimePlus = 2;
constexpr uint32_t kTimeZeros = 4;  // "0:05.00" instead of "5.00"

// Hundredths are cut off, a leading zero is a blank. Negative times get their minus sign without a flag. 0 and
// kUnsetTicks are written as no time passed: "0:00.00" with kTimeZeros, else "0.00".
std::string format_race_time(int32_t ticks, uint32_t flags, TimeStyle style);

}  // namespace nfsu
