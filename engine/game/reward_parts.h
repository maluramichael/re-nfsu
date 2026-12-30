#pragma once
// The unique parts that TJ (Junkman) and Samantha give away after some won career events: what is offered, how it looks
// on the car, and taking one. One part per event. No graphics; the screens are in frontend/reward_screens.h.
// Read from Speed.exe 1.4: 0x4ab670 (which screen follows a race), 0x4c6cb0 and 0x4c7360 (Junkman), 0x4c7790,
// 0x4c85b0 and 0x4c8720 (Samantha). Details in docs/frontend/karriere-bildschirme.md.
#include <string>
#include <vector>

#include "assets/track_data.h"
#include "game/career.h"
#include "game/parts_shop.h"

namespace nfsu {

enum class RewardGiver { None, Junkman, Samantha };

// Who waits after this event was won: kind 2 the Junkman, kind 3 with a part of level 4 Samantha (0x5a0320).
RewardGiver reward_giver(const CareerEvent& event);

// The performance paths (UpgradeSpec) whose Junkman part is unlocked and not taken yet, in the order of the reward
// categories. What was not chosen at an earlier event is offered again.
std::vector<int> junkman_offers(const Career& career);

// The slot of a body reward (0x5a0500), the inverse of visual_price_row: vinyls go to the first of the four layers.
int reward_slot(const CareerEvent& event);

struct BodyOffer {
    const CarPart* part = nullptr;
    uint32_t icon = 0;  // texture hash, vinyls all have CAR_THUMB (0x4c79df)
};

// Samantha's parts of level 4 for the career car, in database order. Rims: one size per model, the largest that fits.
std::vector<BodyOffer> samantha_offers(const PartsShop& shop, const CareerEvent& event);

// The career car with this part. A vinyl replaces all other vinyls, a hood takes the hood vinyls and decals away.
CarPartChoices with_reward_part(const PartsShop& shop, const CarPart& part);

// One of the vinyls Samantha gives away.
bool samantha_vinyl(const CarPart& part);

// Own the part and put it on the car.
void take_reward_part(PartsShop& shop, const CarPart& part);

}  // namespace nfsu
