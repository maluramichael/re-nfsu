#include "physics/slipstream.h"

#include <algorithm>
#include <cmath>

#include "physics/dynamics_tables.h"

namespace nfsu {
namespace {

constexpr float kMinSpeed = 1.0f;         // 0x706288, m/s
constexpr float kMaxDistance = 60.0f;     // 0x70629c, m
constexpr float kMinDistance = 0.00001f;  // 0x6ccb7c, also the shortest wake
constexpr float kConeCos = 0.95f;         // 0x6b7b50

// Length of the wake in m over the speed in m/s, header 0x7062b4, points 0x706280.
constexpr float kWakeLengthPts[4][2] = {{0, 0}, {1, 0}, {5, 10}, {150, 60}};
constexpr dyn::PairTable kWakeLength{4, kWakeLengthPts};
// Strength over distance / length, header 0x7062a0, data 0x700d3c.
constexpr float kWakeData[6] = {1, 0.9f, 0.75f, 0.55f, 0.3f, 0};
constexpr dyn::UniformTable kWake{6, 0, 1, kWakeData};

}  // namespace

float slipstream_of(Vec3 position, const SlipstreamSource& source) {
    const float speed = std::sqrt(dot(source.velocity, source.velocity));
    if (speed < kMinSpeed) return 0;
    const Vec3 ahead = source.position - position;
    const float distance = std::sqrt(dot(ahead, ahead));
    if (distance < kMinDistance || distance > kMaxDistance) return 0;
    const float along = dot(source.velocity * (1.0f / speed), ahead) / distance;
    const float centred = (along - kConeCos) / (1.0f - kConeCos);
    if (centred < 0) return 0;
    const float wake = kWakeLength(speed) * centred;
    if (wake < kMinDistance) return 0;
    return kWake(std::min(distance / wake, 1.0f));
}

float slipstream(size_t self, const std::vector<SlipstreamSource>& sources) {
    float sum = 0;
    for (size_t i = 0; i < sources.size() && sum < kSlipstreamMax; ++i)
        if (i != self) sum += slipstream_of(sources[self].position, sources[i]);
    return std::min(sum, kSlipstreamMax);
}

}  // namespace nfsu
