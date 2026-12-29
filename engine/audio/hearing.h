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

// Which side of the player's car faces the listener, 0 the exhaust .. kFullEngineSide the engine (0x52c140).
constexpr int kFullEngineSide = 1024;
// From the record of the car (EngineSoundInfo): what it is behind the car and from the hood camera.
struct EngineSideRule {
    int behind = 0;
    int hood = 0;
};
struct CarView {
    bool hood = false;  // hood camera
    Vec3 ear, position, forward;
};
int engine_side(const EngineSideRule& rule, const CarView& view);

}  // namespace nfsu::audio
