#include "audio/tyre_sounds.h"

#include <algorithm>
#include <cmath>

#include "audio/hearing.h"
#include "audio/voice_tone.h"

namespace nfsu::audio {
namespace {

constexpr float kStep = 1.0f / 60.0f;  // the original steps once per frame
constexpr float kFullStrength = 1024;
constexpr float kHalfTrack = 0.8f;  // m, own value: the tyres of a side beside the middle of the car
constexpr SoundReaches kReaches{{20, 90}, {20, 80}, {20, 60}};  // m, 0x6f4420

constexpr float kDegrees = 57.2957795f;                           // 0x6cc9f4
constexpr float kMoving = 0.5f;                                   // m/s, 0x6cc7dc
constexpr float kSlowestSlide = 1;                                // m/s forward, 0x6b72dc
constexpr float kBrakePedal = 0.15f;                              // 0x6cca10
constexpr float kInnerShare = 0.5f;                               // of the slide on the side that leads, 0x6b6598
constexpr float kLooseShare = 11579 / 32767.f;                    // 0x6f7eac
constexpr int kSlideFall = 60, kCrawlRise = 30, kCrawlFall = 39;  // per frame, 0x6b6548, 0x6b6558, 0x6b6568

// A slip in m/s times gain, cut off at both ends.
struct SlipRange {
    float gain, low, high;
};

// What differs between a race and drifting (tables 0x6b64b8 to 0x6b65b8).
struct Tuning {
    SlipRange spin, brake;
    float grip_limit;              // share of the grip in use from which a tyre counts as sliding
    int grip_frames;               // at 60 per second, for more than so many before it is heard (0.15 and 0.12 s)
    int slide_rise;                // per frame
    float sideways_share;          // of the way in the slide, the rest is the angle
    float backwards_share;         // of the way in the braking, the rest is the slip
    float angle_from, angle_full;  // rad
};
constexpr Tuning kRoad{{1.81f, 0.64f, 11}, {1.21f, 0.57f, 9}, 0.55f, 9, 29, 0.85f, 0.65f, 0.25f, 0.4f};
constexpr Tuning kDrift{{0.64f, 1.9f, 12.3f}, {0.76f, 1.73f, 13.5f}, 0.5f, 7, 20, 0.419f, 0.775f, 0.31f, 0.6f};
// Tyres of level 2 and 3 on the road.
constexpr float kGoodGripLimit = 0.29f;
constexpr int kGoodSlideRise = 22;

Tuning tuning(bool good_tyres, bool drift) {
    if (drift) return kDrift;
    Tuning t = kRoad;
    if (good_tyres) {
        t.grip_limit = kGoodGripLimit;
        t.slide_rise = kGoodSlideRise;
    }
    return t;
}

float cut(float slip, const SlipRange& range) {
    return std::clamp(slip * range.gain, range.low, range.high);
}

float share(float value, const SlipRange& range) {
    return (value - range.low) / (range.high - range.low);
}

int follow(int from, int to, int rise, int fall) {
    return std::clamp(to, from - fall, from + rise);
}

// Dirt, grass and the like (0x527f1c).
bool loose(int surface) {
    return surface == 8 || surface == 9 || surface == 14 || surface == 15 || surface == 22;
}

float length(const Vec3& v) {
    return std::sqrt(dot(v, v));
}

}  // namespace

// Where the car goes, seen from the car.
struct TyreSounds::Way {
    explicit Way(const RaceSoundInput& in) {
        const float speed = length(in.velocity);
        if (speed <= 0) return;
        const float ahead = dot(in.velocity, in.forward);
        const float to_left = in.forward.x * in.velocity.y - in.forward.y * in.velocity.x;
        sideways = std::fabs(to_left) / speed;
        backwards = (std::max)(0.0f, -ahead / speed);
        if (ahead >= kSlowestSlide) angle = std::atan2(-to_left, ahead);
    }
    float sideways = 0, backwards = 0;  // shares of the way
    float angle = 0;                    // rad, positive: slides to the right
};

// Both wheels of a side together.
struct TyreSounds::Wheels {
    Wheels(const RaceSoundInput& in, bool left) {
        for (const WheelSound& w : in.wheels) {
            if (w.left != left) continue;
            grip_use = (std::max)(grip_use, w.grip_use);
            if (!w.grounded) continue;
            slip_long += w.slip_long;
            slip_side += w.slip_side;
        }
    }
    float slip_long = 0, slip_side = 0;  // m/s
    float grip_use = 0;
};

float SkidAverage::add(float value) {
    last_[next_] = value;
    next_ = (next_ + 1) % last_.size();
    count_ = (std::min)(count_ + 1, last_.size());
    float sum = 0;
    for (const float v : last_) sum += v;
    return sum / static_cast<float>(count_);
}

TyreSounds::TyreSounds(TyreSetup setup, const std::shared_ptr<const SoundPatch>& rules, uint32_t seed)
    : good_tyres_(setup.level > 1), drift_(setup.drift) {
    constexpr size_t kMostVoices = 5;  // channels per side
    for (size_t k = 0; k < sides_.size(); ++k) {
        Side& side = sides_[k];
        side.left = k == 0;
        if (!rules) continue;
        const size_t first = static_cast<size_t>(LoopChannel::Skid1) + k * kMostVoices;
        for (size_t i = 0; i < (std::min)(rules->voice_count(), kMostVoices); ++i)
            side.loops.emplace_back(static_cast<LoopChannel>(first + i));
        side.rules.emplace(rules, seed + static_cast<uint32_t>(k));
        for (const SkidParam pitch : {SkidParam::PitchA, SkidParam::PitchB, SkidParam::PitchC})
            side.rules->set(pitch, kPatchPitchUnit);
        side.rules->set(SkidParam::Drift, setup.drift ? 1 : 0);
    }
}

int TyreSounds::skid(Side& side, const Wheels& wheels, float speed) const {
    const Tuning t = tuning(good_tyres_, drift_);
    if (speed <= kMoving) return 0;
    side.gripless_frames = wheels.grip_use > t.grip_limit ? side.gripless_frames + 1 : 0;
    if (side.gripless_frames <= t.grip_frames) return 0;
    return static_cast<int>((wheels.grip_use - t.grip_limit) / (1 - t.grip_limit) * kFullStrength);
}

void TyreSounds::slide(Side& side, const Way& way) const {
    const Tuning t = tuning(good_tyres_, drift_);
    const float turned = std::clamp((std::fabs(way.angle) - t.angle_from) / (t.angle_full - t.angle_from), 0.0f, 1.0f);
    const float amount = turned * (1 - t.sideways_share) + way.sideways * t.sideways_share;
    side.slide = follow(side.slide, static_cast<int>(static_cast<float>(side.skid) * amount), t.slide_rise, kSlideFall);
    const bool outer = side.left != (way.angle > 0);  // the side the car slides to carries it
    side.strength.slide =
        static_cast<int>((static_cast<float>(side.slide) + kFullStrength * amount) * (outer ? 1.0f : kInnerShare));
}

void TyreSounds::brake(Side& side, const Way& way, const Wheels& wheels, bool braking) const {
    const Tuning t = tuning(good_tyres_, drift_);
    const float slip = cut(wheels.slip_long < 0 ? std::fabs(wheels.slip_side) : 0.0f, t.brake);
    const float held = side.brake.add(std::trunc(share(slip, t.brake) * kFullStrength));
    const float backwards = braking ? static_cast<float>(side.skid) * way.backwards * t.backwards_share : 0.0f;
    side.crawl = follow(side.crawl, static_cast<int>(backwards), kCrawlRise, kCrawlFall);
    side.strength.brake = static_cast<int>((1 - t.backwards_share) * (braking ? std::trunc(held) : 0.0f)) +
                          static_cast<int>(t.backwards_share * static_cast<float>(side.crawl));
}

void TyreSounds::step(const RaceSoundInput& in) {
    const Way way(in);
    const SlipRange spin = tuning(good_tyres_, drift_).spin;
    for (Side& side : sides_) {
        const Wheels wheels(in, side.left);
        const float mean = side.spin.add(cut((std::max)(0.0f, wheels.slip_long), spin));
        side.strength.spin = static_cast<int>(share(mean, spin) * kFullStrength);
        side.skid = skid(side, wheels, in.speed);
        slide(side, way);
        brake(side, way, wheels, in.braking > kBrakePedal);
    }
}

void TyreSounds::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    rest_ += dt;
    const int steps = static_cast<int>(rest_ / kStep);
    rest_ -= steps * double{kStep};
    for (int k = 0; k < steps; ++k) step(in);
    for (Side& side : sides_) sound(side, in, dt, out);
}

void TyreSounds::sound(Side& side, const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    if (!side.rules) return;
    PatchState& rules = *side.rules;
    std::array<int, 2> ground{};
    size_t known = 0;
    for (const WheelSound& w : in.wheels)
        if (w.left == side.left && known < ground.size()) ground[known++] = w.surface;
    if (ground[0] == ground[1]) side.surface = ground[0];

    const Vec3 to_left{-in.forward.y, in.forward.x, 0};
    const Vec3 place = in.position + to_left * (side.left ? kHalfTrack : -kHalfTrack);
    const float heard = heard_from(kReaches, in.ear, in.look, place).volume * (loose(side.surface) ? kLooseShare : 1);
    for (const SkidParam volume : {SkidParam::VolumeA, SkidParam::VolumeB, SkidParam::VolumeC})
        rules.set(volume, static_cast<int>(static_cast<float>(kPatchFullVolume) * heard));
    rules.set(SkidParam::Spin, side.strength.spin);
    rules.set(SkidParam::Slide, (std::min)(side.strength.slide, 1024));
    rules.set(SkidParam::Brake, (std::min)(side.strength.brake, 1023));
    rules.set(SkidParam::Azimuth, patch_azimuth(heard_angle(in.ear, in.look, place)));
    rules.set(SkidParam::Angle, static_cast<int>(std::fabs(Way(in).angle) * kDegrees));
    rules.set(SkidParam::Speed, static_cast<int>(in.speed * kMphPerMs));
    rules.advance(dt);
    for (size_t i = 0; i < side.loops.size(); ++i) side.loops[i].set(voice_tone(rules.voices()[i], Bank::Skid), out);
}

void TyreSounds::mute(std::vector<SoundCommand>& out) const {
    for (const Side& side : sides_)
        for (const SoundLoop& loop : side.loops) loop.mute(out);
}

}  // namespace nfsu::audio
