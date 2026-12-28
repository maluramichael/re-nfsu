#include "audio/passing_objects.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "audio/hearing.h"

namespace nfsu::audio {
namespace {

constexpr float kHalfPi = 1.57079633f;
constexpr float kSilentSpeed = 18, kFullSpeed = 40;  // m/s, 0x6b63b4, 0x6b63b0
constexpr float kPitchSpeed = 50;                    // m/s at which a sample plays as recorded, 0x6b63b8
constexpr float kVolume = 0.5f;                      // 0x3fff, 0x534c91
constexpr uint8_t kLampSlot = 1, kPillarSlot = 9;    // index 0..4 and 8 of ENV_STATIC
constexpr int kLampSamples = 5;

// 1 straight ahead, 0 at the side; behind the camera it starts at 1 again, as in the original (0x534f60).
float ahead(float angle) {
    return 1 - std::fmod(std::fabs(angle), kHalfPi) / kHalfPi;
}

}  // namespace

PassingObjects::PassingObjects(std::vector<SoundSphere> spheres, uint32_t seed)
    : random_(seed),
      spheres_(std::move(spheres)),
      inside_(spheres_.size()),
      lamps_{{Voice(LoopChannel::Lamp1), Voice(LoopChannel::Lamp2)}},
      pillars_{{Voice(LoopChannel::Pillar1), Voice(LoopChannel::Pillar2)}} {}

void PassingObjects::pass(size_t sphere, const RaceSoundInput& in, std::vector<SoundCommand>& out) {
    const SoundSphere& object = spheres_[sphere];
    const bool lamp = object.kind == SoundSphere::Kind::LampPost;
    Pair& pair = lamp ? lamps_ : pillars_;
    const int id = static_cast<int>(sphere);
    if (in.speed <= kSilentSpeed || pair.voices[0].sphere == id || pair.voices[1].sphere == id) return;
    const float speed = (std::min)(in.speed, kFullSpeed);
    const float angle = heard_angle(in.ear, in.look, object.centre);
    Voice& voice = pair.voices[pair.next];
    pair.next = 1 - pair.next;
    voice.sphere = id;
    // The distance to the camera counts from 20 m on (preset 0x6f4c00), a sphere starts closer than that.
    voice.volume = kVolume * (speed - kSilentSpeed) / (kFullSpeed - kSilentSpeed) * ahead(angle) * ahead(angle);
    const auto slot = lamp ? static_cast<uint8_t>(kLampSlot + random_.below(kLampSamples)) : kPillarSlot;
    voice.sound.play({{Bank::Street, slot}, voice.volume, speed / kPitchSpeed, -std::sin(angle), SoundClass::Passing},
                     out);
}

void PassingObjects::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    for (Pair* pair : {&lamps_, &pillars_}) {
        for (Voice& v : pair->voices) {
            if (v.sphere < 0) continue;
            const Vec3& at = spheres_[static_cast<size_t>(v.sphere)].centre;
            v.sound.set(v.volume, -std::sin(heard_angle(in.ear, in.look, at)), dt, out);
        }
    }
    for (size_t i = 0; i < spheres_.size(); ++i) {
        if (spheres_[i].kind == SoundSphere::Kind::Intersection) continue;
        const bool now = spheres_[i].contains(in.position);
        if (now && !inside_[i]) pass(i, in, out);
        inside_[i] = now;
    }
}

void PassingObjects::mute(std::vector<SoundCommand>& out) const {
    for (const Pair* pair : {&lamps_, &pillars_})
        for (const Voice& v : pair->voices) v.sound.mute(out);
}

}  // namespace nfsu::audio
