#include "hud/hud_formulas.h"

#include <algorithm>
#include <cmath>

#include "physics/drag_shift.h"

namespace nfsu::hud {
namespace {

constexpr double kTickSeconds = 0.00025;  // 0x6cca38

// Folding von 0x4a0ea0 und 0x4a1460: über 360 (0x6cc934) minus 360, unter 0 gilt 360 - Winkel.
float fold_degrees(float a) {
    if (a > 360.0f) a -= 360.0f;
    if (a < 0.0f) a = 360.0f - a;
    return a;
}

// Zwei Ziffern rückwärts ab Stelle pos; blank_leading: führende Null als Leerzeichen
// (BuildTimeString 0x586090: "if (v % 10 == 0 && v < 10) ' '").
void put_digits(std::string& s, size_t pos, int v, bool blank_leading) {
    for (int k = 0; k < 2; ++k) {
        s[pos - k] = (blank_leading && v % 10 == 0 && v < 10) ? ' ' : char('0' + v % 10);
        v /= 10;
    }
}

}  // namespace

int32_t ftol(double v) {
    return static_cast<int32_t>(v);
}  // Abschneiden wie 0x674898

float angle16_sin(uint16_t angle) {
    double x = double(angle) * double(9.58738019107841e-05f);  // 0x6cc980
    double sign = 1.0;
    if (x >= double(4.71238899230957f)) {           // 0x6cca90
        x -= double(6.2831854820251465f);           // 0x6cca48
    } else if (x >= double(1.5707963705062866f)) {  // 0x6cca40
        x -= double(3.1415927410125732f);           // 0x6cca44
        sign = -1.0;                                // 0x6cc8a8
    }
    const double x2 = x * x, x3 = x2 * x, x5 = x3 * x2, x7 = x5 * x2, x9 = x7 * x2;
    const double r = x - x3 * double(0.1666666716337204f) + x5 * double(0.008333333767950535f) -
                     x7 * double(0.00019841270113829523f) + x9 * double(2.7557318844628753e-06f);
    return float(r * sign);
}

int32_t degrees_to_angle16(float degrees) {
    return ftol(double(degrees) * double(0.01745329238474369f) * double(10430.3779296875f));
}

float tach_needle_degrees(float rpm, float max_rpm) {
    float t = rpm / max_rpm;
    t = std::min(1.0f, std::max(0.0f, t));  // 0x6cc7a4 = 0, 0x6cc7bc = 1
    float from = 44.0f, to = 215.0f;        // 0x6cc950, 0x6cc80c
    if (max_rpm >= 10000.0f) {              // 0x6cc94c
        from = 45.0f;                       // 0x6cc948
        to = 225.0f;                        // 0x6cc944
    } else if (max_rpm >= 9000.0f) {        // 0x6cc940
        from = 50.0f;                       // 0x6cc93c
        to = 210.0f;                        // 0x6cc938
    }
    return fold_degrees(from + (to - from) * t);
}

float turbo_needle_degrees(float boost, float from, float to) {
    const float span = to <= from ? (360.0f - from) + to : to - from;
    return fold_degrees((boost + 1.0f) * 0.5f * span + from);  // 0x6cc7bc = 1, 0x6cc7dc = 0.5
}

TachFaces tach_faces(float max_rpm, float redline_rpm) {
    // Schwellen 0x6ccad8 9500, 0x6ccad4 8500, 0x6ccacc 7500 (Skalenende) und 0x6cc940 9000, 0x6ccad0 8000,
    // 0x6ccac8 7000, 0x6ccac4 6500 (rot), Zeichenketten 0x6ca6a0..0x6ca718.
    const std::string base = "3RDPERSON_";
    TachFaces f;
    if (max_rpm >= 9500.0f) {
        f.lines = base + "10500LINES";
        f.red = base + (redline_rpm >= 9000.0f ? "9000RED" : "8500RED");
    } else if (max_rpm >= 8500.0f) {
        f.lines = base + "9500LINES";
        f.red = base + (redline_rpm >= 8000.0f ? "8000RED" : "7500RED");
    } else if (max_rpm < 7500.0f) {
        f.lines = base + "7500LINES";
        f.red = base + (redline_rpm >= 6500.0f ? "6500RED2" : "6000RED");
    } else {
        f.lines = base + "8500LINES";
        if (redline_rpm >= 7000.0f)
            f.red = base + "7000RED";
        else if (redline_rpm >= 6500.0f)
            f.red = base + "6500RED";
        // sonst setzt 0x432a30 keinen Wert: der Aufrufer behält die Textur aus dem Paket
    }
    return f;
}

char gear_char(int game_gear) {
    // 0x6fb7b0: ff 'A', 00 'R', 01 'N', 02 '1', 03 '2', 04 '3', 05 '4', 06 '5', 07 '6', 08 '7'
    static const signed char kGears[10][2] = {{-1, 'A'}, {0, 'R'}, {1, 'N'}, {2, '1'}, {3, '2'},
                                              {4, '3'},  {5, '4'}, {6, '5'}, {7, '6'}, {8, '7'}};
    for (const auto& g : kGears)
        if (g[0] == game_gear) return g[1];
    return 'X';
}

int32_t speed_display(float speed_mps, bool metric) {
    return ftol(std::fabs(speed_mps) * (metric ? 3.6f : 2.237f));  // 0x6ccadc, 0x6cc9f0
}

bool shift_light_on(float rpm, float shift_rpm, int shift_class, int game_gear, bool shift_mode) {
    const float threshold = shift_rpm - 0.95f * drag::shift_window(shift_class, game_gear);  // 0x6fff58
    return shift_mode && rpm > threshold;
}

uint32_t position_suffix_hash(int position) {
    static const uint32_t kSuffix[10] = {0x7447c0e3, 0xbc4ce12f, 0x63eb6a03, 0xbd498562, 0x46573b3f,
                                         0xbc4cae38, 0xbd383957, 0xe2ab0284, 0x438da7c0, 0xbcdd9448};
    if (position == 10) return 0xbcdd9448;
    return kSuffix[unsigned(position) % 10];
}

std::string format_race_time(int32_t ticks, uint32_t flags) {
    const bool zeros = (flags & kTimeZeros) != 0;
    if (ticks == 0 || ticks == 0x7fffffff) return zeros ? "00:00:00" : "--:--:--";
    if (ticks < 0) flags |= 1;
    const int32_t t = ticks < 0 ? -ticks : ticks;
    // Time_TicksToClockParts 0x5864f0
    const int32_t whole = t / 4000;
    const int hours = whole / 3600, minutes = (whole % 3600) / 60, seconds = (whole % 3600) % 60;
    const int hundredths = ((t % 4000) * 1000 / 4000) / 10;
    std::string s;
    if (hours != 0) {
        s = zeros ? "00h:00:00" : "--h:--:--";  // Stil 2: Fall "default" (0x6b963c / 0x6b9630)
        put_digits(s, 1, hours, true);
        put_digits(s, 5, minutes, false);
        put_digits(s, 8, seconds, false);
    } else if (minutes != 0) {
        s = zeros ? "00:00:00" : "--:--:--";  // 0x6b95f4 / 0x6c72dc
        put_digits(s, 1, minutes, true);
        put_digits(s, 4, seconds, false);
        put_digits(s, 7, hundredths, false);
    } else if (seconds != 0) {
        if (zeros) {
            s = " 0:00:00";  // 0x6b95b8
            s[1] = '0';
            put_digits(s, 4, seconds, false);
        } else {
            s = "   --:--";  // 0x6b95ac
            put_digits(s, 4, seconds, true);
        }
        put_digits(s, 7, hundredths, false);
    } else {
        if (zeros) {
            s = " 0:00:00";
            s[1] = '0';
            put_digits(s, 4, 0, false);
        } else {
            s = "    0:--";  // 0x6b957c
        }
        put_digits(s, 7, hundredths, false);
    }
    if (flags & 1)
        s[0] = '-';
    else if (flags & 2)
        s[0] = '+';
    return s;
}

int countdown_number(int32_t since_countdown, int32_t since_start, float step) {
    if (since_start >= 0) return float(double(since_start) * kTickSeconds) > step ? 0 : 4;
    if (since_countdown < 0) return 0;
    const float t = float(double(since_countdown) * kTickSeconds);
    if (t < step) return 3;
    if (t < step + step) return 2;
    if (t < step * 3.0f) return 1;  // 0x6cc7ac
    return 4;
}

float countdown_progress(int32_t since_countdown, int32_t since_start, float step) {
    if (step == 0.0f) return 0.0f;
    if (since_start >= 0) {
        const float s = float(double(since_start) * kTickSeconds);
        if (step <= s) return 1.0f;
        return s / step;
    }
    if (since_countdown < 0) return 0.0f;
    const float t = float(double(since_countdown) * kTickSeconds);
    if (t < step) return (t - step * 0.0f) / step;
    const float two = step + step;
    if (t < two) return (t - step) / step;
    if (step * 3.0f <= t) return 0.0f;
    return (t - two) / step;
}

int32_t countdown_alpha(float progress) {
    const int32_t x = ftol(double(progress) * -5898240.0);      // 0x6ccd20
    const int32_t angle = 0x4000 - x / 360;                     // Division über 0xb60b60b7 (x / 360, zur Null hin)
    return ftol(double(angle16_sin(uint16_t(angle))) * 255.0);  // 0x6cc974
}

float countdown_scale(float progress) {
    return 2.0f * progress + 1.0f;
}  // 0x6b6b70, 0x6cc7bc

void hermite_follow(float& value, float& velocity, float target, float t) {
    const float v = velocity;
    const float d = target - value;
    const float a = (v - d) - d;
    const float b = (d * 3.0f - v) - v;  // 0x6cc7ac = 3
    value = ((a * t + b) * t + v) * t + value;
    velocity = (b + b + a * 3.0f * t) * t + v;
}

std::array<uint32_t, 6> nitro_bar_colors(uint32_t base, float total, float left) {
    const uint32_t rgb = base & 0xffffff;
    std::array<uint32_t, 6> out{};
    out.fill(rgb);  // alpha 0: empty
    if (total <= 0) return out;
    const float bars = std::max(0.0f, left / total * 6.0f);
    const int full = std::min(int(bars), 6);
    for (int i = 0; i < full; ++i) out[size_t(5 - i)] = base;
    const float part = bars - float(full);
    if (full < 6 && part > 0) out[size_t(5 - full)] = uint32_t(int(part * 192.0f)) << 24 | rgb;  // 0x6ccc04
    return out;
}

std::vector<int> leaderboard_order(int player, int racers, int rows) {
    std::vector<int> ahead, behind;
    // One ahead, one behind, in turns, as long as there is a row besides the leader's and the player's. With more than
    // four racers the original writes one row too many; it never has more.
    int left = rows - (player > 0 ? 2 : 1), before = player - 1, after = player + 1;
    while (left > 0 && (before > 0 || after < racers)) {
        if (before > 0) ahead.push_back(before--), --left;
        if (after < racers && left > 0) behind.push_back(after++), --left;
    }
    std::vector<int> out = {0};
    out.insert(out.end(), ahead.rbegin(), ahead.rend());
    if (player > 0) out.push_back(player);
    out.insert(out.end(), behind.begin(), behind.end());
    return out;
}

}  // namespace nfsu::hud
