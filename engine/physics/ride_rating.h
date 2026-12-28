#pragma once
// How strong a car is as one number, and the upgrade levels that bring a car to a given strength. The career tunes its
// opponents this way (Speed.exe 1.4: rating 0x57f2b0, search 0x57f700 and 0x57f970, called by 0x4b4040),
// every other race too (0x4b4380).
#include "physics/car_info.h"

namespace nfsu {

struct RideRating {
    float value = 0;    // RideInfo+0x428, Vehicle::performance_measure
    int car_class = 3;  // RideInfo+0x424, Vehicle::performance_class
};
RideRating ride_rating(const CarInfo& stock, const UpgradeSpec& spec, DriveMode mode = DriveMode::Street);

// Opponent rating -1 (0x57f700): the car takes the player's levels, then the levels move until its rating is within 5
// points of the player's.
UpgradeSpec match_player_rating(const CarInfo& stock, const UpgradeSpec& player, float player_rating,
                                DriveMode mode = DriveMode::Street);

// Opponent rating 0..10 (0x57f970): the target is that many tenths of the way from 140 to 771 points, whatever the
// player drives. Only the nitrous level still comes from the player.
float fixed_rating_target(int rating);
UpgradeSpec match_fixed_rating(const CarInfo& stock, int rating, int player_nitrous,
                               DriveMode mode = DriveMode::Street);

}  // namespace nfsu
