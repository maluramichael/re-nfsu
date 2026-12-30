#pragma once
// What the sounds of a contact with a wall, the road or another car share: how long it lasts and how far it is heard.
#include "audio/hearing.h"
#include "audio/sound_commands.h"

namespace nfsu::audio {

constexpr float kContactGap = 0.3f;                                  // s without a push until it is over, 0x7000d8
constexpr SoundReaches kContactReach{{10, 80}, {10, 30}, {10, 30}};  // m, 0x6f47a0
constexpr float kSameDirection = 0.8f;                               // cosine between two impulses, 0x6cc95c

// Whether b goes on with the contact a: the same two cars, the same car on the same polygon of the road, or the same
// car on a wall of nearly the same direction.
bool same_contact(const WorldHitSound& a, const WorldHitSound& b);

}  // namespace nfsu::audio
