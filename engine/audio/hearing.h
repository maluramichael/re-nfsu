#pragma once
// From which side the player hears a place.
#include "core/math.h"

namespace nfsu::audio {

constexpr float kMphPerMs = 2.237f;  // 0x6cc9f0, the volume curves of the original count in mph

// Angle in the plane from the direction look of the camera at ear, in radians, positive to the left.
float heard_angle(const Vec3& ear, const Vec3& look, const Vec3& from);

// How far a sound carries by the direction it comes from: full volume up to near metres, silent at far.
struct SoundReach {
    float near_m = 0, far_m = 0;
};
struct SoundReaches {
    SoundReach front, side, back;
};
// 0..1 at a distance in m (0x52e380, curve 0x52e26c). angle: radians from the view direction.
float distance_volume(const SoundReaches& reaches, float meters, float angle);

// What is left of a sound from a place at the camera at ear with the direction look.
struct Heard {
    float volume = 0;  // 0..1
    float pan = 0;     // -1 left .. 1 right
};
Heard heard_from(const SoundReaches& reaches, const Vec3& ear, const Vec3& look, const Vec3& from);

}  // namespace nfsu::audio
