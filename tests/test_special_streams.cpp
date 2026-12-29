// The recordings of a blown engine and a totaled car (audio/special_streams.h).
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "../app/race_sound_input.h"
#include "audio/game_sounds.h"
#include "audio/special_streams.h"
#include "check.h"
#include "fpu24.h"
#include "game/race_simulation.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = RaceSimulation::kStep;

// The special streams of one race, and what they have started.
struct Listener {
    explicit Listener(const std::string& game_dir)
        : sounds(mixer, std::make_shared<StreamBank>(special_stream_path(game_dir)), 1) {}

    void hear(const RaceSoundInput& in) {
        const SpecialStreams::Voices before = sounds.voices();
        sounds.update(in);
        for (size_t v = 0; v < before.size(); ++v) {
            const auto& now = sounds.voices()[v];
            if (now && (!before[v] || before[v]->voice != now->voice)) started.push_back(now->stream);
        }
    }
    // How many streams of a group were started.
    int count(SpecialGroup group) const {
        return static_cast<int>(std::count_if(started.begin(), started.end(),
                                              [&](size_t stream) { return stream / 3 == static_cast<size_t>(group); }));
    }

    Mixer mixer;
    SpecialStreams sounds;
    std::vector<size_t> started;
};

RaceSetup setup_of(int track, DriveMode mode) {
    RaceSetup s;
    s.track_id = track;
    s.laps = 1;
    s.mode = mode;
    return s;
}

// The player at full gas for some seconds after GO, without a shift up.
void rev_without_shifting(RaceSimulation& sim, Listener& listener, int seconds) {
    while (sim.race().state() != RaceState::Running) sim.update(kDt);
    VehicleControls c;
    c.automatic = false;
    c.throttle = 1;
    RaceSoundInput in;
    for (int i = 0; i < 60 * seconds; ++i) {
        const Vehicle& car = *sim.racer(0).vehicle;
        c.shift = car.gear() < 1 && !car.shifting() ? 1 : 0;
        sim.set_player_controls(c);
        sim.update(kDt);
        app::fill_sound_input(in, sim);
        listener.hear(in);
    }
}

}  // namespace

NFSU_TEST_DATA(special_streams_once_per_race) {
    Listener blown(game_dir);
    RaceSoundInput in;
    blown.hear(in);
    check(blown.started.empty(), "silent while the car is whole");
    in.wrecks[0].engine_blown = true;
    in.paused = true;
    blown.hear(in);
    check(blown.started.empty(), "nothing starts in the pause");
    in.paused = false;
    for (int i = 0; i < 10; ++i) blown.hear(in);
    check(blown.started.size() == 1 && blown.count(SpecialGroup::EngineBlown) == 1, "blown engine: one of group 0");
    in.wrecks[0].totaled = true;
    for (int i = 0; i < 10; ++i) blown.hear(in);
    check(blown.started.size() == 2 && blown.count(SpecialGroup::Totaled) == 1, "totaled after it: one of group 1");
    check(blown.mixer.voice_count() == 2, "both sound at once");

    Listener totaled(game_dir);
    in.wrecks[0] = {true, true};
    for (int i = 0; i < 10; ++i) totaled.hear(in);
    check(totaled.started.size() == 1 && totaled.count(SpecialGroup::Totaled) == 1,
          "a crash ruins the engine too, only the crash is heard");
}

NFSU_TEST_DATA(special_streams_two_voices) {
    Listener listener(game_dir);
    RaceSoundInput in;
    in.train = Vec3{50, 0, 0};
    listener.hear(in);
    in.wrecks[0].engine_blown = true;
    listener.hear(in);
    in.wrecks[0].totaled = true;
    listener.hear(in);
    const SpecialStreams::Voices& voices = listener.sounds.voices();
    check(listener.started.size() == 3, "train, engine and crash have started");
    check(voices[0] && voices[0]->group == SpecialGroup::Totaled && voices[1] &&
              voices[1]->group == SpecialGroup::EngineBlown,
          "the crash takes the voice of the train, the higher group");
}

NFSU_TEST_DATA(special_streams_two_players) {
    Listener listener(game_dir);
    RaceSoundInput in;
    in.wrecks[0].engine_blown = in.wrecks[1].engine_blown = true;
    for (int i = 0; i < 10; ++i) listener.hear(in);
    check(listener.count(SpecialGroup::EngineBlown) == 2 && listener.started[0] != listener.started[1],
          "each player's engine, two different recordings");
}

NFSU_TEST_DATA(special_streams_engine_in_a_race) {
    const Fpu24 fpu;
    constexpr int kSeconds = 25;
    Listener drag(game_dir), street(game_dir);
    RaceSimulation drag_race(game_dir, setup_of(1206, DriveMode::Drag));
    rev_without_shifting(drag_race, drag, kSeconds);
    check(drag_race.race().racer(0).retired == kDragBlownEngine, "drag race: the engine blows without a shift up");
    check(drag.started.size() == 1 && drag.count(SpecialGroup::EngineBlown) == 1, "and is heard once");
    RaceSimulation street_race(game_dir, setup_of(1001, DriveMode::Street));
    rev_without_shifting(street_race, street, kSeconds);
    check(street.started.empty(), "circuit: nothing");
}

NFSU_TEST_DATA(special_streams_crash_in_a_race) {
    const Fpu24 fpu;
    for (const bool blown_before : {false, true}) {
        const std::string name = blown_before ? "after a blown engine: " : "";
        Listener listener(game_dir);
        RaceSetup setup = setup_of(1206, DriveMode::Drag);
        setup.opponent_cars = {"GOLF"};  // the race goes on while the opponent drives
        RaceSimulation sim(game_dir, setup);
        while (sim.race().state() != RaceState::Running) sim.update(kDt);
        RaceSoundInput in;
        const auto step = [&] {
            sim.update(kDt);
            app::fill_sound_input(in, sim);
            listener.hear(in);
        };
        Vehicle& car = *sim.racer(0).vehicle;
        // The engine blows after one second of too much heat.
        for (int i = 0; blown_before && i < 90; ++i) {
            car.set_engine_heat(1);
            step();
        }
        // Across the road into the wall.
        const RouteSample from = sim.race().route().at(300);
        car.glide(from.point + Vec3{0, 0, 0.6f}, std::atan2(from.tangent.y, from.tangent.x) + 1.2f, 60);
        for (int i = 0; i < 60 * 4; ++i) step();
        check(sim.drag()->car(0).totaled, name + "the wall totals the car");
        check(sim.race().racer(0).retired == (blown_before ? kDragBlownEngine : kDragTotaled),
              name + "out of the race");
        check(listener.count(SpecialGroup::Totaled) == 1 &&
                  listener.count(SpecialGroup::EngineBlown) == (blown_before ? 1 : 0),
              name + "one recording of each");
    }
}
