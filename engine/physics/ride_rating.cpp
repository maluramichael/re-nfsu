#include "physics/ride_rating.h"

#include <algorithm>
#include <bitset>
#include <cmath>

#include "physics/vehicle.h"

namespace nfsu {
namespace {

constexpr float kTolerance = 5.0f;        // pushed by 0x4b4258 and 0x4b427d, doubles with every round without a match
constexpr float kLowestRating = 140.0f;   // 0x6f0d58
constexpr float kHighestRating = 771.0f;  // 0x6f0d5c
constexpr size_t kNitrous = 4;
constexpr size_t kMoved[] = {2, 5, 0, 3};      // 0x6f0f58: the paths the search moves
constexpr size_t kFollowing[] = {1, 6, 7, 8};  // 0x6f0f68: these get the rounded mean of the moved ones

// Vehicle works out the rating while it is built and does not ask for ground there.
struct NoGround : GroundSource {
    bool query(const Vec3& /*p*/, GroundHit& /*out*/) const override { return false; }
};

struct Goal {
    float rating = 0;
    int nitrous = 0;  // the player's level
    DriveMode mode = DriveMode::Street;
};

class Search {
public:
    // Starts with the car without parts.
    Search(const CarInfo& stock, const Goal& goal) : stock_(stock), goal_(goal) { rate(); }
    bool close(float tolerance) const { return std::fabs(goal_.rating - rating_) <= tolerance; }
    void restart(const UpgradeSpec& spec) {
        spec_ = spec;
        rate();
    }
    // The 15 subsets of the four moved paths, small ones first (0x6f0f78). Every path of the subset goes one level
    // towards the target.
    void round(float tolerance) {
        for (size_t paths = 1; paths <= 4; ++paths)
            for (unsigned subset = 1; subset < 16; ++subset) {
                if (std::bitset<4>(subset).count() != paths) continue;
                if (close(tolerance)) return;
                for (size_t i = 0; i < 4 && !close(tolerance); ++i) {
                    if (!(subset >> i & 1u)) continue;
                    int& level = spec_.level[kMoved[i]];
                    level = rating_ < goal_.rating ? std::min(level + 1, 3) : std::max(level - 1, 0);
                    rate();
                }
                follow();
            }
    }
    const UpgradeSpec& spec() const { return spec_; }

private:
    void rate() { rating_ = ride_rating(stock_, spec_, goal_.mode).value; }
    void follow() {
        int sum = 0;
        for (const size_t path : kMoved) sum += spec_.level[path];
        const int mean = std::clamp((sum + 2) / 4, 0, 3);
        for (const size_t path : kFollowing) spec_.level[path] = mean;
        spec_.level[kNitrous] = goal_.nitrous >= 0 && goal_.nitrous <= 3 ? goal_.nitrous : mean;
        rate();
    }

    const CarInfo& stock_;
    Goal goal_;
    UpgradeSpec spec_;
    float rating_ = 0;
};

}  // namespace

RideRating ride_rating(const CarInfo& stock, const UpgradeSpec& spec, DriveMode mode) {
    const NoGround none;
    const Vehicle car(upgraded(stock, spec, mode), none);
    return {car.performance_measure(), car.performance_class()};
}

UpgradeSpec match_player_rating(const CarInfo& stock, const UpgradeSpec& player, float player_rating, DriveMode mode) {
    // The original first asks whether the car without parts is close enough already.
    Search s(stock, {player_rating, player.level[kNitrous], mode});
    for (float tolerance = kTolerance; !s.close(tolerance); tolerance *= 2.0f) {
        s.restart(player);
        s.round(tolerance);
        if (s.close(tolerance)) break;
    }
    return s.spec();
}

float fixed_rating_target(int rating) {
    return kLowestRating + (kHighestRating - kLowestRating) * float(rating) * 0.1f;
}

UpgradeSpec match_fixed_rating(const CarInfo& stock, int rating, int player_nitrous, DriveMode mode) {
    Search s(stock, {fixed_rating_target(rating), player_nitrous, mode});
    for (float tolerance = kTolerance; !s.close(tolerance); tolerance *= 2.0f) {
        s.round(tolerance);
        if (s.close(tolerance)) break;
    }
    return s.spec();
}

}  // namespace nfsu
