#pragma once
// What a race outside the career starts with.
#include "game/race_simulation.h"
#include "mode.h"
#include "scene/car_model.h"

namespace nfsu::app {

// Track, cars, laps, kind of race and traffic from the menu's request and the command line.
RaceSetup quick_race_setup(const Options& opt, const ModeRequest& request, const CarCatalog& catalog);

}  // namespace nfsu::app
