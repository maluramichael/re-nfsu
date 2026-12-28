#include "audio/tunnel_rush.h"

#include <algorithm>

namespace nfsu::audio {
namespace {

constexpr float kFromSpeed = 45 / 2.23694f;          // m/s, 45 mph, 0x6cc948
constexpr float kStraight = 0.8f;                    // cosine between heading and way, 0x6cc95c
constexpr float kVolume = 18000 / 32767.f;           // 0x6f4f40
constexpr float kFade = 0.15f;                       // s, 0x52ba50
constexpr uint8_t kEnterSlot = 12, kLeaveSlot = 13;  // index 0xb and 0xc of ENV_STATIC

bool fast_and_straight(const RaceSoundInput& in) {
    return in.speed >= kFromSpeed && dot(normalize(in.forward), normalize(in.velocity)) >= kStraight;
}

}  // namespace

void TunnelRush::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    const bool crossed = in.tunnel.inside != inside_;
    inside_ = in.tunnel.inside;
    if (crossed && inside_) rushes_ = in.tunnel.rush;
    const bool allowed = rushes_ && fast_and_straight(in);
    if (crossed && allowed) {
        air_.play({{Bank::Street, inside_ ? kEnterSlot : kLeaveSlot}, kVolume, 1, 0}, out);
        return;
    }
    // The original starts its fade anew in every frame, so a slow or sliding car only takes the first step of it.
    air_.set(allowed ? kVolume : kVolume * (std::max)(0.0f, 1 - dt / kFade), 0, dt, out);
}

}  // namespace nfsu::audio
