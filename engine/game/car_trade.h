#pragma once
// Trading the career car for another one ("Trade In" in the garage of the career). Rules after Speed.exe 1.4, read in
// words from the disassembly of an own copy (docs/module-garage.md, section "Trading the career car"):
//   offer 0x4c3240, price 0x4c2ed0 and 0x4c3730, parts 0x57fb80, performance value 0x57f260.
// No graphics; the screens are in frontend/garage_screens.h.
#include <array>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "game/career.h"
#include "physics/car_info.h"
#include "physics/car_performance.h"

namespace nfsu {

// Performance value of a car with its installed performance parts, 0 to 10 for the span of the original and not
// clamped (0x57f260: (RideInfo +0x428 - 140) * 10 / 631).
class CarRatings {
public:
    explicit CarRatings(std::vector<CarInfo> cars) : cars_(std::move(cars)), limits_(performance_limits(cars_)) {}
    static CarRatings load(const ChunkFile& globalb) { return CarRatings(load_car_infos(globalb)); }
    float rating(const std::string& car, const std::array<int, 11>& levels,
                 const std::array<bool, 11>& junkman = {}) const;
    // The three bars of the menus (physics/car_performance.h).
    [[nodiscard]] CarPerformance performance(const std::string& car, const UpgradeSpec& spec) const;

private:
    std::vector<CarInfo> cars_;
    PerformanceLimits limits_;
};

// What the player pays, negative = what he gets: 3500 for each point of the performance value (0x6ccdd8).
int trade_cost(float old_rating, float new_rating);

// The parts of one car carried over to another one (0x57fb80): body parts become the part of the new car with the same
// level and number, bought parts that fit every car stay, decals and vinyls stay in their places.
CarPartChoices carry_over_parts(const CarPartDatabase& db, const CarTypeInfo& from, const CarTypeInfo& to,
                                const CarPartChoices& parts);

struct TradeOffer {
    CarTypeInfo car;
    int cost = 0;          // negative: paid out
    CarPartChoices parts;  // the parts of the career car on this one
};

// Every unlocked tuner car except the career car, in the order of the car table.
std::vector<TradeOffer> trade_offers(const Career& career, const CarPartDatabase& db,
                                     const std::vector<CarTypeInfo>& cars, const CarRatings& ratings);

// Takes the offer: car, cash and parts. The performance parts stay, bought body parts count as bought on the new car.
// false: not enough cash, nothing changed.
bool trade_career_car(Career& career, const CarPartDatabase& db, const std::vector<CarTypeInfo>& cars,
                      const TradeOffer& offer);

}  // namespace nfsu
