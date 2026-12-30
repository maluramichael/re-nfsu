#pragma once
// Bridge from the contacts of the simulation to the sound of hits on walls, the road and cars
// (audio/world_hit_sounds.h).
#include <vector>

#include "audio/sound_commands.h"
#include "game/race_simulation.h"
#include "physics/body_contact.h"

namespace nfsu::app {

// contacts: of this frame, from RaceSimulation::take_body_contacts.
void fill_world_hits(audio::RaceSoundInput& in, const RaceSimulation& sim, const std::vector<BodyContact>& contacts);

// Two cars at a contact (0x531ac0): their sides when they stand beside each other, else nose or tail.
struct HeadedCar {
    Vec3 center, forward;
};
audio::HitPart part_hit(const HeadedCar& a, const HeadedCar& b, Vec3 point);

// The part of a car a polygon of the track hits (0x531dd0), from its axes and the direction of the impulse.
audio::HitPart part_on_track(Vec3 forward, Vec3 up, Vec3 impulse);

}  // namespace nfsu::app
