#pragma once
// The car in the tunnel behind the menus. One car (Speed.exe 1.4, 0x748850) stays for as long as the program runs, also
// over a race: a screen replaces it, the others leave it as it is.
#include <string>

#include "assets/car_livery.h"

namespace nfsu::frontend {

class FrontEndFlow;

struct SceneCar {
    std::string name;  // CarTypeInfo name, empty = none yet
    CarPartChoices parts;
    int brake_level = 0;  // as CarOptions
    int engine_level = 0;
};
bool operator==(const SceneCar& a, const SceneCar& b);
bool operator!=(const SceneCar& a, const SceneCar& b);

// The car for the open screen. last: the one shown until now, also by the menu before the last race.
[[nodiscard]] SceneCar scene_car(const FrontEndFlow& flow, const SceneCar& last);

}  // namespace nfsu::frontend
