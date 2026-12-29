// Race times as text (core/race_time.h): FormatRaceTime 0x586580 and its templates in 0x586090.
#include <string>

#include "check.h"
#include "core/language.h"
#include "core/race_time.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

void expect(int32_t ticks, uint32_t flags, TimeStyle style, const std::string& expected) {
    const std::string s = format_race_time(ticks, flags, style);
    check(s == expected, std::to_string(ticks) + " ticks, flags " + std::to_string(flags) + ": '" + s + "' expected '" +
                             expected + "'");
}

constexpr int32_t kSecond = kTicksPerSecond;

}  // namespace

NFSU_TEST(race_time_text) {
    const auto points = [](int32_t ticks, uint32_t flags, const char* text) {
        expect(ticks, flags, TimeStyle::Points, text);
    };
    points(65 * kSecond + 2000, kTimeZeros, " 1:05.50");
    points(65 * kSecond + 2000, 0, " 1:05.50");
    points(12 * kSecond + 1360, kTimeZeros, " 0:12.34");
    points(12 * kSecond + 1360, 0, "   12.34");
    points(3 * kSecond + 200, 0, "    3.05");
    points(2000, 0, "    0.50");
    points(2000, kTimeZeros, " 0:00.50");
    points(600 * kSecond, 0, "10:00.00");
    points(754 * kSecond + 3999, kTimeZeros, "12:34.99");
    points(3725 * kSecond, 0, " 1h:02:05");
    for (const int32_t none : {0, kUnsetTicks}) {
        points(none, kTimeZeros, " 0:00.00");
        points(none, 0, "    0.00");
    }
}

NFSU_TEST(race_time_signs) {
    const auto points = [](int32_t ticks, uint32_t flags, const char* text) {
        expect(ticks, flags, TimeStyle::Points, text);
    };
    points(-5 * kSecond, kTimeZeros, "-0:05.00");
    points(-5 * kSecond, kTimePlus, "-   5.00");
    points(65 * kSecond, kTimePlus, "+1:05.00");
    points(754 * kSecond + 2240, kTimePlus, "+12:34.5");
    points(-754 * kSecond, 0, "-12:34.0");
}

NFSU_TEST(race_time_styles) {
    const int32_t t = 89 * kSecond + 3520;
    expect(t, 0, TimeStyle::Points, " 1:29.88");
    expect(t, 0, TimeStyle::Colons, " 1:29:88");
    expect(t, 0, TimeStyle::Quotes, " 1'29\"88");
    expect(12 * kSecond, 0, TimeStyle::Colons, "   12:00");
    expect(12 * kSecond, 0, TimeStyle::Quotes, "   12\"00");
    expect(3725 * kSecond, 0, TimeStyle::Colons, " 1h:02:05");
    expect(3725 * kSecond, 0, TimeStyle::Quotes, " 1h:02'05\"");

    const auto style = [](const char* language) { return find_language(language)->time_style; };
    for (const char* l : {"English", "Dutch", "Korean", "Chinese"}) check(style(l) == TimeStyle::Points, l);
    for (const char* l : {"German", "Spanish", "Swedish"}) check(style(l) == TimeStyle::Colons, l);
    for (const char* l : {"French", "Italian"}) check(style(l) == TimeStyle::Quotes, l);
}

// The same time on the race display and on the pages after the race: ticks and hundredths are cut off, never rounded.
NFSU_TEST(race_time_from_seconds) {
    check(race_ticks(75.5) == 75 * kSecond + 2000, "75.5 s");
    check(race_ticks(89.88999) == 89 * kSecond + 3559, "part of a tick");
    expect(race_ticks(89.8899), 0, TimeStyle::Colons, " 1:29:88");
    expect(race_ticks(59.9999), 0, TimeStyle::Points, "   59.99");
}
