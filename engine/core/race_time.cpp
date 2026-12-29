#include "core/race_time.h"

namespace nfsu {
namespace {

std::string two_digits(int v) {
    return {static_cast<char>('0' + v / 10 % 10), static_cast<char>('0' + v % 10)};
}

std::string blank_padded(int v) {
    std::string s = two_digits(v);
    if (v < 10) s[0] = ' ';
    return s;
}

}  // namespace

int32_t race_ticks(double seconds) {
    return static_cast<int32_t>(seconds * kTicksPerSecond);
}

std::string format_race_time(int32_t ticks, uint32_t flags, TimeStyle style) {
    if (ticks == kUnsetTicks) ticks = 0;
    if (ticks < 0) {
        flags |= kTimeMinus;
        ticks = -ticks;
    }
    // Time_TicksToClockParts 0x5864f0
    const int32_t whole = ticks / kTicksPerSecond;
    const int hours = whole / 3600, minutes = whole / 60 % 60, seconds = whole % 60;
    const int hundredths = ticks % kTicksPerSecond * 100 / kTicksPerSecond;

    const bool quotes = style == TimeStyle::Quotes;
    const char after_minutes = quotes ? '\'' : ':';
    std::string s;
    if (hours != 0) {  // no hundredths, so points and colons look the same
        s = blank_padded(hours) + "h:" + two_digits(minutes) + after_minutes + two_digits(seconds);
        if (quotes) s += '"';
    } else {
        if (minutes != 0)
            s = blank_padded(minutes) + after_minutes + two_digits(seconds);
        else if ((flags & kTimeZeros) != 0)
            s = std::string(" 0") + after_minutes + two_digits(seconds);
        else
            s = "   " + blank_padded(seconds);
        s += quotes ? '"' : style == TimeStyle::Colons ? ':' : '.';
        s += two_digits(hundredths);
    }

    if ((flags & (kTimeMinus | kTimePlus)) != 0) {
        // The sign takes the blank in front. With two digits there the text moves right and loses its last character
        // (0x586171, 0x586291).
        if (s[0] != ' ') s = ' ' + s.substr(0, s.size() - 1);
        s[0] = (flags & kTimeMinus) != 0 ? '-' : '+';
    }
    return s;
}

}  // namespace nfsu
