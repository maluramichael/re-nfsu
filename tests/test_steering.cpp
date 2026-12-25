// Steering against the original routine 0x460930 of Speed.exe 1.4, run in an emulator with the same inputs: 30 s at
// 60 frames with taps and holds both ways, part deflection, counter steering in a slide, full throttle and speed rising
// from 8 to 58 m/s, ratio 1. Expected values are single angles and the sum.
#include <cmath>
#include <cstdio>
#include <string>

#include "check.h"
#include "physics/steering.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

SteeringFrame frame(int n) {
    const int t = n % 600;
    SteeringFrame f;
    if ((t >= 30 && t < 45) || (t >= 80 && t < 140) || (t >= 500 && t < 560))
        f.input = 1;
    else if ((t >= 60 && t < 75) || (t >= 150 && t < 156) || (t >= 200 && t < 260))
        f.input = -1;
    else if (t >= 300 && t < 420)
        f.input = 0.6f;
    else if (t >= 420 && t < 480)
        f.input = -0.3f;
    if (t >= 100 && t < 140) f.slip_angle = -0.25f;
    if (t >= 210 && t < 250) f.slip_angle = 0.2f;
    if (t >= 330 && t < 380) f.slip_angle = -0.3f;
    f.forward_speed = 8.0f + 50.0f * float(n) / 1800.0f;
    f.speed = f.forward_speed / std::cos(f.slip_angle);
    f.throttle = 1;
    f.dt = 1.0f / 60.0f;
    f.now = float(n + 1) / 60.0f;
    return f;
}

}  // namespace

NFSU_TEST(steering_like_original) {
    constexpr float kSum = 15666.0f;
    const struct {
        int n;
        float degrees;
    } expected[] = {{33, 10.140f},   {44, 36.716f},   {64, -14.705f}, {95, 20.819f},  {139, 43.962f},
                    {155, -10.893f}, {230, -22.736f}, {320, 17.216f}, {345, 7.751f},  {450, -7.125f},
                    {530, 27.911f},  {660, -2.752f},  {744, 0.000f},  {1095, 0.000f}, {1739, 7.630f}};
    Steering steering;
    float sum = 0;
    size_t next = 0;
    std::string off;
    for (int n = 0; n < 1800; ++n) {
        steering.update(frame(n), 1.0f);
        sum += std::fabs(steering.degrees());
        if (next < std::size(expected) && expected[next].n == n) {
            if (std::fabs(steering.degrees() - expected[next].degrees) > 0.02f) {
                char line[96];
                std::snprintf(line, sizeof(line), " frame %d: %.3f instead of %.3f", n, double(steering.degrees()),
                              double(expected[next].degrees));
                off += line;
            }
            ++next;
        }
    }
    check(off.empty() && next == std::size(expected), "steering angles like 0x460930" + off);
    char line[96];
    std::snprintf(line, sizeof(line), "sum of the angles %.1f degrees (original %.1f)", double(sum), double(kSum));
    check(std::fabs(sum - kSum) < 2.0f, line);
}
