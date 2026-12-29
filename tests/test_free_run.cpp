// Free run of the quick race (docs/module-free-run.md): from the menu into a race without opponents and without an end,
// with the traffic of street races.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "fpu24.h"
#include "frontend/front_end_flow.h"
#include "frontend/teleport.h"
#include "game/race_simulation.h"
#include "hud/hud_model.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

RaceSetup free_run(int track, bool reverse = false) {
    RaceSetup setup;
    setup.track_id = track;
    setup.reverse = reverse;
    setup.free_run = true;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC"};  // ignored
    setup.traffic_level = kQuickRaceTraffic;
    return setup;
}

struct Moves {
    int road = 0, side_street = 0, wrong_place = 0, too_many = 0, met = 0;
    std::vector<Vec3> last;  // positions of the step before
};

// Counts one step: cars that jumped to a new place, and once per second the cars near the player.
void count_step(const RaceSimulation& sim, bool reverse, bool full_second, Moves& m) {
    const Traffic& traffic = *sim.traffic();
    const Vec3 player = sim.racer(0).vehicle->position();
    for (size_t i = 0; i < traffic.size(); ++i) {
        const TrafficCar& c = traffic.car(i);
        const Vec3 now = c.vehicle->position();
        const bool moved = std::hypot(now.x - m.last[i].x, now.y - m.last[i].y) > 12.0f;
        m.last[i] = now;
        if (c.state == TrafficState::Parked) continue;
        m.met += full_second && std::hypot(now.x - player.x, now.y - player.y) < 100.0f;
        if (!moved) continue;
        if (c.spawn_point >= 0) {
            ++m.side_street;
            continue;
        }
        ++m.road;
        // 5 m of tolerance: the player moved on by one step since.
        const float d = sim.race().route().wrap_distance(c.route_distance, sim.race().racer(0).sample.distance);
        m.wrong_place += std::fabs(d) < 245.0f || (reverse ? -d : d) > 505.0f;
    }
}

void check_traffic(const std::string& game_dir, int track, bool reverse) {
    const std::string id = std::to_string(track) + (reverse ? " reverse" : "");
    RaceSimulation sim(game_dir, free_run(track, reverse));
    const Traffic& traffic = *sim.traffic();
    // NOLINTNEXTLINE(bugprone-signed-char-misuse): s8 as in 0x4b3ac0
    const int table = sim.track_info().traffic_count[2 * kQuickRaceTraffic + (reverse ? 1 : 0)];
    // On a full track 100 tries can fail to find a place, the car is missing then.
    check(int(traffic.size()) <= table && int(traffic.size()) >= table - 2,
          id + ": " + std::to_string(traffic.size()) + " of " + std::to_string(table) + " cars have a place");
    Moves m;
    m.last.resize(traffic.size());
    for (size_t i = 0; i < traffic.size(); ++i) m.last[i] = traffic.car(i).vehicle->position();
    int before = 0;
    // Two minutes: on 1007 the first car only comes after more than a minute.
    for (int s = 0; s < 60 * 120; ++s) {
        sim.update(RaceSimulation::kStep);
        sim.take_events();
        count_step(sim, reverse, s % 60 == 0, m);
        if (s % 60 == 59) {
            m.too_many += traffic.teleports() - before > 2;
            before = traffic.teleports();
        }
    }
    std::printf("     %s: %u cars, moved %d along the road, %d in side streets, %d times one within 100 m\n",
                id.c_str(), unsigned(traffic.size()), m.road, m.side_street, m.met);
    check(m.road + m.side_street > 0 && m.met > 0, id + ": the player meets traffic");
    check(m.wrong_place == 0, id + ": new places at least 250 m away, at most 500 m along the nodes (" +
                                  std::to_string(m.wrong_place) + ")");
    check(m.too_many == 0, id + ": one car per second");
}

}  // namespace

NFSU_TEST(free_run_hud) {
    hud::HudState s;
    s.style = true;
    s.racers = 1;
    const hud::HudSettings set;
    check((hud::compute_hud_mask(s, set).lo & 0x20000) != 0, "a race shows the style points");
    s.free_run = true;
    const hud::HudMask m = hud::compute_hud_mask(s, set);
    check((m.lo & 0x20000) == 0 && (m.lo & 0x200) == 0, "free run: no style points and no position");
    check((m.lo & 0x500) == 0x500 && (m.lo & 0x40) && (m.lo & 1), "free run: laps, gauges and map stay");

    RacerStatus r;
    r.lap = 6;
    check(r.display_lap(0) == 7 && r.display_lap(2) == 2, "free run counts laps without a limit");
}

NFSU_TEST_DATA(free_run_from_menu) {
    using frontend::FrontEndFlow;
    using frontend::MenuKey;
    using frontend::RaceMode;
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.update(3000);
    flow.press(MenuKey::Accept);  // QUICK RACE
    flow.update(16);
    check(flow.screen() == FrontEndFlow::Screen::ModeSelect, "list of the race types");
    const auto focused_label = [&flow] { return flow.player().state(flow.player().focus()).label_hash; };
    for (int k = 0; k < 7 && focused_label() != 0xcc4e72b1u; ++k) flow.press(MenuKey::Down);
    check(focused_label() == 0xcc4e72b1u, "FREE RUN is in the list");
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::CarSelect && flow.mode() == RaceMode::FreeRun, "choice of the car");
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::TrackSelect, "choice of the track");
    std::vector<int> forward, reverse;
    for (const frontend::TrackEntry& e : flow.track_entries()) (e.reverse ? reverse : forward).push_back(e.id);
    std::sort(forward.begin(), forward.end());
    std::sort(reverse.begin(), reverse.end());
    const std::vector<int> circuits = {1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008};
    check(forward == circuits && reverse == circuits, "the eight tracks with mode bit 0x10, in both directions");
    const int track = flow.track_id();
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::RaceOptions, "options of the race");
    flow.press(MenuKey::Right);  // traffic is its only row
    flow.press(MenuKey::Accept);
    const auto r = flow.take_race_request();
    check(r && r->mode == RaceMode::FreeRun && r->track_id == track, "the options start the free run");
    check(r && r->options.traffic == 2, "with the traffic of the options");
    check(std::string(race_event_name(RaceMode::FreeRun)) == "freerun", "the race gets the event freerun");
}

// Several minutes on the clock and more laps than a race has: the run goes on.
NFSU_TEST_DATA(free_run_does_not_end) {
    const Fpu24 fpu;
    RaceSimulation sim(game_dir, free_run(1001));
    check(sim.racer_count() == 1, "alone on the track");
    check(sim.race().lap_target() == 0, "lap target 0 (0x4b5090)");
    check(sim.traffic() && sim.traffic()->size() > 0, "with traffic");
    int laps = 0, finished = 0;
    while (sim.race().race_time() < 600) {
        sim.update(RaceSimulation::kStep);
        for (const RaceEvent& e : sim.take_events()) {
            laps += e.type == RaceEventType::LapCompleted;
            finished += e.type == RaceEventType::Finished;
        }
    }
    std::printf("     1001: %d laps in 600 s, %d traffic cars moved\n", laps, sim.traffic()->teleports());
    check(laps > 3, "more laps than a quick race has (" + std::to_string(laps) + ")");
    check(finished == 0 && !sim.race().racer(0).finished && sim.race().state() == RaceState::Running,
          "still running after ten minutes");
}

// Street rules: one car per second at most (0x6b5a30), on the road never closer than 250 m to the player. The limit of
// 500 m has a sign in the original (0x59a598), so it only counts along the node order.
NFSU_TEST_DATA(free_run_traffic) {
    const Fpu24 fpu;
    for (const int track : {1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008})
        for (const bool reverse : {false, true}) check_traffic(game_dir, track, reverse);
}
