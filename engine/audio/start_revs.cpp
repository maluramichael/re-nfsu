#include "audio/start_revs.h"

#include <algorithm>

namespace nfsu::audio {
namespace {

// Own values, chosen by the look of the original's two swells: 4 and 6 s long, two or three blips each.
constexpr int kFewestBlips = 2, kMostBlips = 3;
constexpr float kTopRpm = 9700;                               // one blip of each swell goes that far
constexpr float kLowestPeak = 6000, kHighestPeak = 9200;      // the others
constexpr float kLowestValley = 3500, kHighestValley = 6500;  // between two blips
constexpr float kRise = 12000, kFall = 4500;                  // 1/10000 of the highest engine speed per s
constexpr float kOpenLoad = 95, kClosedLoad = 25;             // 0..100
constexpr float kLoadChange = 250;                            // per s

// Rest at idle between two swells (0x6b66b8, 0x6b66bc). The longer the wait for GO, the shorter: divided by the
// seconds so far over 2.1 (0x6b66c0), at least 1 and at most 3.
constexpr float kShortestPause = 0.5f, kLongestPause = 1.8f;
constexpr float kHurrySeconds = 2.1f, kMostHurry = 3;

// Before GO the original leads speed and load back by 300 and 10 per frame, here taken as 1/60 s.
constexpr float kSettleSeconds = 1;
constexpr float kSettleRpm = 300 * 60, kSettleLoad = 10 * 60;

float approach(float from, float to, float most) {
    return from + std::clamp(to - from, -most, most);
}

}  // namespace

// The first pause is a part of a whole one, so that the cars do not all begin together.
StartRevs::StartRevs(uint32_t seed) : random_(seed), pause_(random_.between(0, kLongestPause)) {}

void StartRevs::begin_swell() {
    blips_ = static_cast<int>(random_.between(kFewestBlips, kMostBlips + 1));
    full_blip_ = static_cast<int>(random_.between(1, static_cast<float>(blips_ + 1)));
    open_throttle();
}

void StartRevs::open_throttle() {
    phase_ = Phase::Rising;
    target_ = blips_ == full_blip_ ? kTopRpm : random_.between(kLowestPeak, kHighestPeak);
}

void StartRevs::close_throttle() {
    phase_ = Phase::Falling;
    --blips_;
    target_ = blips_ > 0 ? random_.between(kLowestValley, kHighestValley) : 0;  // the last one falls to idle
}

void StartRevs::rest() {
    phase_ = Phase::Resting;
    pause_ = random_.between(kShortestPause, kLongestPause) / std::clamp(elapsed_ / kHurrySeconds, 1.0f, kMostHurry);
}

void StartRevs::settle(const EngineDrive& car, float dt) {
    rpm_ = approach(rpm_, car.rpm, kSettleRpm * dt);
    load_ = approach(load_, 0, kSettleLoad * dt);
    if (rpm_ == car.rpm && load_ == 0) phase_ = Phase::Over;
}

EngineDrive StartRevs::update(const EngineDrive& car, float until_go, float dt) {
    if (until_go <= 0) phase_ = Phase::Over;
    if (over()) return car;
    if (until_go <= kSettleSeconds) phase_ = Phase::Settling;
    elapsed_ += dt;
    const float idle = car.rpm;
    switch (phase_) {
        case Phase::Resting:
            rpm_ = idle;
            load_ = approach(load_, 0, kLoadChange * dt);
            pause_ -= dt;
            if (pause_ <= 0) begin_swell();
            break;
        case Phase::Rising:
            rpm_ = approach(rpm_, target_, kRise * dt);
            load_ = approach(load_, kOpenLoad, kLoadChange * dt);
            if (rpm_ == target_) close_throttle();
            break;
        case Phase::Falling: {
            const float low = (std::max)(target_, idle);
            rpm_ = approach(rpm_, low, kFall * dt);
            load_ = approach(load_, kClosedLoad, kLoadChange * dt);
            if (rpm_ != low) break;
            if (blips_ > 0)
                open_throttle();
            else
                rest();
            break;
        }
        case Phase::Settling:
            settle(car, dt);
            break;
        case Phase::Over:
            break;
    }
    EngineDrive heard = car;
    heard.rpm = rpm_;
    heard.throttle = load_ / 100;
    heard.load = load_;
    return heard;
}

}  // namespace nfsu::audio
