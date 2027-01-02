// What a race is made of: the setup the simulation gets and the look of every car.
#include "race_mode.h"

#include <algorithm>
#include <string>

#include "career_store.h"
#include "config/settings.h"
#include "game/career_race.h"
#include "graphics_wiring.h"
#include "net_play.h"
#include "platform/os.h"
#include "quick_race_setup.h"

namespace nfsu::app {
namespace {

constexpr const char* kOpponentPaints[] = {"GLOSS_L1_COLOR01", "GLOSS_L1_COLOR03", "GLOSS_L1_COLOR07"};

// Two players with the same car and looks: the second one gets another colour to tell them apart. A paint among the
// parts would win over the colour, so it goes.
void repaint(std::string& paint, CarPartChoices& parts) {
    paint = kOpponentPaints[1];
    const auto is_paint = [](const auto& part) { return part.first == uint8_t(CarSlot::BasePaint); };
    parts.erase(std::remove_if(parts.begin(), parts.end(), is_paint), parts.end());
}

// The parts of a racer that is not of the other game: the first player's, the second player's, the preset of a career
// opponent or none.
CarPartChoices own_parts(const ModeRequest& request, bool first, const SecondPlayer* second, const CarPreset* preset) {
    if (first) return request.car_parts;
    if (second) return second->car_parts;
    if (preset) return preset->parts;
    return {};
}

}  // namespace

// What the simulation is told: the race between games, the career, a series or the quick race of the switches.
RaceSetup RaceSession::race_setup(const ModeRequest& request, const CareerRun* run, bool repeatable) const {
    const Options& opt = ctx_.options;
    RaceSetup setup;
    if (ctx_.net) {
        setup = netrace::make_race_setup(ctx_.net->game());
    } else if (run) {
        setup = career_race_setup(*run, request.levels, request.junkman);
    } else if (request.series) {
        setup = career_race_setup(*request.series, request.levels, request.junkman);
    } else {
        setup = quick_race_setup(opt, request, *catalog_);
    }
    if (request.options) {
        const bool own_laps = !request.series && !setup.knockout && setup.mode != DriveMode::Drag;
        apply_quick_race_options(*request.options, own_laps, setup);
    }
    setup.autodrive = opt.autodrive;
    setup.stability_control = ctx_.settings.options.stability_control || computer_drives_;
    if (!ctx_.net) setup.over_car = {opt.over_power, opt.over_grip};  // developer switch -overcar, the player's car
    setup.tune = opt.tune;
    setup.drift_physics =
        !ctx_.net && ctx_.career && ctx_.career->career && ctx_.career->career->cheats().drift_physics();
    // -traffic goes before the event and nfsu.ini; traffic = off only leaves out the cars.
    if (opt.traffic >= 0 && !ctx_.net)
        setup.traffic_level = race_traffic_level(setup.traffic_level, setup.mode == DriveMode::Drift, opt.traffic);
    setup.traffic_cars = !ctx_.net && (opt.traffic >= 0 || ctx_.settings.traffic);
    setup.street_props = opt.street_props.value_or(ctx_.settings.street_props);
    // Chance (start places in drag 0x4b4610, traffic): check runs start the same every time. The value does not come
    // from the clock (core/frame_clock.h is the only source of time).
    static uint32_t races = 0;
    if (!ctx_.net) setup.seed = repeatable ? uint32_t(track_id_) : GetCurrentProcessId() * 31u + ++races;
    return setup;
}

// Paint, rims and parts of racer k: of the race between games, the switches, the garage or the preset of a career
// opponent.
CarOptions RaceSession::racer_look(size_t k, const ModeRequest& request, const CareerRun* run) const {
    const Options& opt = ctx_.options;
    const SimRacer& r = sim_->racer(k);
    const bool human = k < players_;
    const bool first = k == 0;
    const SecondPlayer* second = human && !first && request.second ? &*request.second : nullptr;
    const netrace::CarDescription* net_car = ctx_.net ? &ctx_.net->car_of_racer(k) : nullptr;
    std::string paint = net_car                           ? net_car->paint
                        : first && request.car == opt.car ? opt.paint
                        : human                           ? ""
                                                          : kOpponentPaints[(k - 1) % 3];
    const std::string rim = net_car ? net_car->rim : first && request.car == opt.car ? opt.rim : "";
    const CarPreset* preset = run && !human && k < run->entrants().size()
                                  ? find_car_preset(ctx_.career->presets, run->entrants()[k].preset)
                                  : nullptr;
    CarPartChoices parts = net_car ? net_car->parts : own_parts(request, first, second, preset);
    if (second && r.car == sim_->racer(0).car && parts == request.car_parts) repaint(paint, parts);
    // Upgraded discs come with the brake upgrade of a player's car; the AI wears the part of its preset.
    const int brake_level = human || net_car ? r.upgrades.level[size_t(kBrakePath)] : 0;
    CarOptions car_options;
    if (!paint.empty()) car_options.paint = paint;
    car_options.rim = rim;
    car_options.parts = parts;
    car_options.brake_level = brake_level;
    car_options.engine_level = human || net_car ? r.upgrades.level[kEnginePath] : 0;
    car_options.lod = car_detail_lod(ctx_.settings.graphics);
    return car_options;
}

}  // namespace nfsu::app
