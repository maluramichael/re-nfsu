// Dragrennen als Ganzes (game/race_simulation mit game/drag_race) auf den sechs Dragstrecken.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "assets/track_data.h"
#include "career_before.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "fpu24.h"
#include "game/career_race.h"
#include "game/race_simulation.h"
#include "physics/drag_shift.h"
#include "pilot_drive.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;
const int kDragTracks[6] = {1201, 1202, 1206, 1207, 1210, 1214};

RaceSetup drag_setup(int track) {
    RaceSetup s;
    s.track_id = track;
    s.laps = 1;
    s.mode = DriveMode::Drag;
    s.difficulty = 1;
    s.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    return s;
}

float lateral_of(const RaceSimulation& sim, size_t i) {
    return sim.race().route().project(sim.racer(i).vehicle->position()).lateral;
}

// Spieler mit Handschaltung: Startdrehzahl halten, kurz vor der Hochschaltdrehzahl schalten.
struct Driver {
    float gas = 0.3f;
    bool pressed = false;
    int shifts = 0;

    VehicleControls drive(const RaceSimulation& sim) {
        const Vehicle& v = *sim.racer(0).vehicle;
        VehicleControls c;
        if (sim.race().state() != RaceState::Running) {
            const float e = (v.shift_up_rpm(0) - 100.0f - v.rpm()) / 800.0f;
            gas = std::clamp(gas + e * kDt * 3.0f, 0.0f, 1.0f);
            c.throttle = std::clamp(gas + e, 0.0f, 1.0f);
            return c;
        }
        const int g = v.gear();
        // Im höchsten Gang vor der Redline vom Gas, sonst geht der Motor auf der Meile kaputt.
        c.throttle =
            g >= v.info().transmission.gear_count && v.rpm() >= v.info().engine.redline_rpm - 50.0f ? 0.0f : 1.0f;
        const bool due = g >= 1 && g < v.info().transmission.gear_count && !v.shifting() &&
                         v.rpm() >= v.shift_up_rpm(g) - 0.2f * v.shift_window();
        if (due && !pressed) c.shift = 1, ++shifts;
        pressed = due;
        // Hindernissen ausweichen wie ein Mensch: Spurtaste antippen, bis die freie Spur gewählt ist.
        if (dodge && v.speed() > 3.0f) {
            const float want = sim.drag()->best_way(0).lane, have = sim.drag()->car(0).lane;
            const bool tap = std::fabs(want - have) > 2.0f && --wait <= 0;
            if (tap) hold = 6, side = want < have ? 1.0f : -1.0f, wait = 30;
            if (hold > 0) c.steer = side, --hold;
        }
        return c;
    }
    bool dodge = false;
    int wait = 0, hold = 0;
    float side = 0;
};

}  // namespace

NFSU_TEST_DATA(drag_setup) {
    const Fpu24 fpu;
    for (const int track : kDragTracks) {
        RaceSimulation sim(game_dir, drag_setup(track));
        const Race& race = sim.race();
        const float length = race.route().length();
        const float start = race.boundaries()[size_t(race.start_index())] * length * 0.01f;
        const float finish = race.boundaries()[size_t(race.finish_index())] * length * 0.01f;
        const std::vector<float> lanes = sim.drag()->lanes().at(start);
        std::printf("     %d: Start %.0f m, Ziel %.0f m (%.0f m), Spuren am Start:", track, start, finish,
                    finish - start);
        for (float l : lanes) std::printf(" %.1f", l);
        std::printf(", Autos:");
        for (size_t i = 0; i < sim.racer_count(); ++i) std::printf(" %.1f", lateral_of(sim, i));
        std::printf("\n");
        // Marker ForwardFinishLine, nicht der Rückfall bei 95 %: eine Viertelmeile gibt es hier nicht.
        check(finish - start > 1590 && finish - start < 1700 && race.lap_target() == 1,
              std::to_string(track) + ": eine Meile bis zum Zielmarker, eine Runde");
        check(lanes.size() >= 4, std::to_string(track) + ": mindestens vier Spuren am Start");
        bool own = true;
        for (size_t i = 0; i < sim.racer_count(); ++i) {
            const float l = lateral_of(sim, i);
            own = own && std::fabs(sim.drag()->lanes().nearest(start, l) - l) < 1.0f;
            for (size_t k = 0; k < i; ++k) own = own && std::fabs(l - lateral_of(sim, k)) > 2.5f;
        }
        check(sim.racer_count() == 4 && own, std::to_string(track) + ": vier Autos, jedes auf seiner Spur");
    }
    // Startplätze: Karriere auf der Pole, Schnellrennen nach Zufall, immer eine Vertauschung von 0..3.
    check(DragRace::grid_slots(4, true, 7)[0] == 0, "Karriere: Spieler auf Platz 1");
    std::vector<int> seen(4, 0);
    for (uint32_t seed = 1; seed < 40; ++seed) {
        std::vector<int> s = DragRace::grid_slots(4, false, seed);
        ++seen[size_t(s[0])];
        std::sort(s.begin(), s.end());
        if (s != std::vector<int>{0, 1, 2, 3}) check(false, "Startplätze doppelt belegt");
    }
    check(seen[0] && seen[1] && seen[2] && seen[3], "Schnellrennen: Spieler kann auf jedem Platz starten");
}

NFSU_TEST_DATA(drag_lane_change) {
    const Fpu24 fpu;
    RaceSimulation sim(game_dir, drag_setup(1201));
    Driver driver;
    auto step = [&](float steer) {
        VehicleControls c = driver.drive(sim);
        c.steer = steer;
        sim.set_player_controls(c);
        sim.update(kDt);
    };
    while (sim.race().state() != RaceState::Running) step(0);
    for (int i = 0; i < 120; ++i) step(0);
    const float from = lateral_of(sim, 0);
    // Eine Spur zur freien Seite: links, wenn dort noch eine ist, sonst rechts.
    const std::vector<float> lanes = sim.drag()->lanes().at(sim.race().racer(0).sample.distance + 30);
    const bool has_left = !lanes.empty() && lanes.front() < from - 2.0f;
    const float key = has_left ? 1.0f : -1.0f;  // Lenkeingabe +1 = links = kleinere Querablage
    for (int i = 0; i < 12; ++i) step(key);
    float peak = 0;
    for (int i = 0; i < 150; ++i) {
        step(0);
        peak = std::max(peak, std::fabs(lateral_of(sim, 0) - from));
    }
    const float to = lateral_of(sim, 0);
    std::printf("     1201 Spurwechsel %s: %.2f -> %.2f (Ziel %.2f), größter Weg %.2f, %.0f km/h\n",
                has_left ? "links" : "rechts", from, to, sim.drag()->car(0).lane, peak,
                sim.racer(0).vehicle->speed() * 3.6f);
    check(std::fabs(std::fabs(to - from) - 3.5f) < 0.8f && (to - from) * key < 0, "Antippen wechselt um eine Spur");
    check(std::fabs(to - sim.drag()->car(0).lane) < 0.6f && peak < 4.6f, "das Auto schwingt nicht über");
    check(sim.drag()->car(0).status == 0 && sim.wall_contacts() == 0, "ohne Wandkontakt");
    // Im Countdown wirkt die Taste nicht.
    RaceSimulation still(game_dir, drag_setup(1201));
    const float before = still.drag()->car(0).lane;
    for (int i = 0; i < 60; ++i) {
        VehicleControls c;
        c.steer = 1;
        still.set_player_controls(c);
        still.update(kDt);
    }
    check(std::fabs(still.drag()->car(0).lane - before) < 0.8f && still.racer(0).vehicle->speed() < 0.5f,
          "an der Linie kein Spurwechsel");
}

NFSU_TEST_DATA(drag_player_race) {
    const Fpu24 fpu;
    // Der Test-Fahrer schaltet selbst und weicht mit den Spurtasten aus.
    RaceSimulation sim(game_dir, drag_setup(1201));
    Driver driver;
    driver.dodge = true;
    for (int i = 0; i < 60 * 90 && !sim.race().racer(0).finished; ++i) {
        sim.set_player_controls(driver.drive(sim));
        sim.update(kDt);
    }
    const RacerStatus& me = sim.race().racer(0);
    const DragCar& car = sim.drag()->car(0);
    std::printf("     1201 Spieler: Ziel %d (Grund %d), %.2f s, Platz %d, %d Schaltungen, %d perfekt, %.0f km/h\n",
                int(me.finished), me.retired, me.finish_time, me.finish_place, car.shifts, car.perfect,
                car.top_speed * 3.6f);
    check(me.finished && me.retired == 0 && me.finish_time > 20 && me.finish_time < 80, "Spieler kommt ins Ziel");
    check(car.shifts == driver.shifts + 1 && car.perfect >= driver.shifts,
          "Start und jede Schaltung gezählt und perfekt");
}

NFSU_TEST_DATA(drag_jump_is_no_fall) {
    const Fpu24 fpu;
    // The crest of 1206 at 270 km/h: the car lands with more than kFallSpeed. That is a jump, not a fall through the
    // world, and must not put the car back to a standstill (NFS-6405).
    const RaceSimulation sim(game_dir, drag_setup(1206));
    Vehicle car = *sim.racer(0).vehicle;
    car.set_pre_race(false);
    car.set_start_line(false);
    constexpr bool kInGear = true;
    car.glide({-560, 787, 30.5f}, 0, 270 / 3.6f, kInGear);
    float fastest = 0;
    bool out = false;
    for (int i = 0; i < 150; ++i) {
        car.step({}, kDt);
        fastest = (std::min)(fastest, car.velocity().z);
        out = out || sim.fell_out(car);
    }
    check(fastest < -RaceSimulation::kFallSpeed && !out && car.wheels_on_ground() == 4,
          "the jump lands: vertical speed " + std::to_string(fastest) + ", z " + std::to_string(car.position().z));
    // Below the world the same fall is one.
    car.glide({-400, 787, -60}, 0, 10);
    out = false;
    for (int i = 0; i < 150; ++i) {
        car.step({}, kDt);
        out = out || sim.fell_out(car);
    }
    check(out, "a car below the world falls out of it");
}

NFSU_TEST_DATA(drag_career_pilot) {
    const Fpu24 fpu;
    // Der Autopilot (Über-Auto) muss den Drag mit Spureingaben und eigenem Schalten gewinnen.
    for (const int track : kDragTracks) {
        RaceSetup setup = drag_setup(track);
        setup.career = true;
        setup.over_car = nfsu::test::kPilotCar;
        std::string tried;
        bool won = false;
        for (int attempt = 0; attempt < nfsu::test::kAttempts && !won; ++attempt) {
            RaceSimulation sim(game_dir, setup);
            nfsu::test::drive_with_pilot(sim, true, 90, attempt);
            const RacerStatus& me = sim.race().racer(0);
            won = me.finished && !me.retired && me.finish_place == 1;
            tried += " " + std::to_string(me.finish_place) + "/" + std::to_string(me.retired);
        }
        check(won, std::to_string(track) + ": Autopilot gewinnt (Platz/Ausfall je Versuch:" + tried + ")");
    }
}

// Without the over-car, in the car the autopilot trades to for a drag. Event 11 with these places at the start is the
// one a driver with fixed shift points and throttle lost in each of five attempts (NFS-6481).
NFSU_TEST_DATA(drag_pilot_stock_car) {
    const Fpu24 fpu;
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CarTypeInfo> types = load_car_types(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const auto car = std::find_if(types.begin(), types.end(), [](const CarTypeInfo& t) { return t.name == "MIATA"; });
    check(car != types.end(), "MIATA is a car of the game");
    if (car == types.end()) return;
    const Career career = nfsu::test::career_before(frontb, *car, 11);
    const CareerEvent& event = *career.event(11);
    const CareerRun run(event, 1, career_entrants(event, career.car(), load_car_presets(frontb)));
    RaceSetup setup = career_race_setup(run, career.levels());
    setup.seed = uint32_t(setup.track_id + 5);
    bool won = false;
    int attempt = 0;
    for (; attempt < 3 && !won; ++attempt) {
        RaceSimulation sim(game_dir, setup);
        nfsu::test::drive_with_pilot(sim, true, 90, attempt);
        won = career_stage_won(run, career_stage_rows(sim, run));
    }
    check(won, "event 11 won without the over-car, attempts: " + std::to_string(attempt));
}

NFSU_TEST_DATA(drag_ai_setups) {
    const Fpu24 fpu;
    // Other difficulty, grid and cars. The first case is the GOLF that stalled (easy, clutch factor 0.4).
    struct Case {
        int track, difficulty;
        bool career;
        uint32_t seed;
        const char* cars[4];
    };
    const Case cases[] = {{1201, 0, false, 3 * 7919 + 1, {"GOLF", "SKYLINE", "SUPRA", "MIATA"}},
                          {1202, 2, false, 7919, {"SKYLINE", "RSX", "S2000", "IMPREZA"}},
                          {1206, 1, true, 0, {"RX7", "FOCUS", "CIVIC", "ECLIPSE"}},
                          {1207, 1, false, 2 * 7919 + 1, {"GOLF", "SKYLINE", "SUPRA", "MIATA"}},
                          {1210, 2, true, 0, {"GOLF", "SKYLINE", "SUPRA", "MIATA"}},
                          {1214, 0, false, 2 * 7919, {"RX7", "FOCUS", "CIVIC", "ECLIPSE"}},
                          {1214, 2, true, 0, {"SKYLINE", "RSX", "S2000", "IMPREZA"}}};
    for (const Case& c : cases) {
        RaceSetup setup = drag_setup(c.track);
        setup.autodrive = true;
        setup.difficulty = c.difficulty;
        setup.career = c.career;
        setup.seed = c.seed;
        setup.player_car = c.cars[0];
        setup.opponent_cars = {c.cars[1], c.cars[2], c.cars[3]};
        RaceSimulation sim(game_dir, setup);
        for (int i = 0; i < 60 * 90 && sim.race().state() != RaceState::Finished; ++i) sim.update(kDt);
        int home = 0;
        for (size_t i = 0; i < sim.racer_count(); ++i)
            home += sim.race().racer(i).finished && !sim.race().racer(i).retired;
        check(home == 4, std::to_string(c.track) + " Schwierigkeit " + std::to_string(c.difficulty) +
                             (c.career ? " Karriere: " : " Schnellrennen: ") + std::to_string(home) + " von 4 im Ziel");
    }
}

NFSU_TEST_DATA(drag_way_around_obstacles) {
    const Fpu24 fpu;
    // 1214 from the lane in the middle: posts at 843 m, then a barrier across the middle at 890 m. Only the ramps
    // outside lead on, so the way there needs a lane change long before the barrier (engine/game/drag_path).
    const RaceSimulation sim(game_dir, drag_setup(1214));
    const Route& route = sim.race().route();
    const DragPath path(route, sim.collision(), sim.drag()->lanes(), sim.racer(0).vehicle->position());
    LaneUser me;
    me.distance = 760;
    me.speed = 50;
    const DragWay way = path.plan(me, 160, {}, nullptr);
    check(way.free > 170 && std::fabs(way.lane) > 7,
          "way around the barrier: free " + std::to_string(way.free) + " m, lateral " + std::to_string(way.lane));
    // At the edge of the grid and still on the way out: no crash, and it leads back.
    me.distance = 300;
    me.lateral = -16;
    me.slope = -0.5f;
    check(path.plan(me, 60, {}, nullptr).lane > -16, "back from the edge");
    // A rival beside the car keeps it on its lane, a car standing on the lane does not.
    me = {};
    me.distance = 300;
    me.speed = 30;
    me.lateral = me.lane = sim.drag()->lanes().nearest(me.distance, 0);
    LaneUser beside = me;
    beside.lateral = beside.lane = me.lateral + 3.5f;
    check(std::fabs(path.plan(me, 40, {beside}, nullptr).lane - me.lateral) < 1.0f, "holds its lane beside a rival");
    ObstacleForecast standing;
    for (RoadObstacle& o : standing.at) o.distance = 380, o.lateral = me.lateral;
    const std::vector<ObstacleForecast> traffic = {standing};
    const DragWay around = path.plan(me, 80, {}, &traffic);
    check(!around.brake && around.free > 80 && std::fabs(around.lane - me.lateral) > 2.4f,
          "drives around a standing car");
}

// The original tells a train by the hash of its model name and totals a car there from 15 on, else from 35 (0x465dd6).
NFSU_TEST_DATA(drag_crash_thresholds) {
    check(string_hash("TrainEngine") == 0x24cebc53u && string_hash("TrainCar") == 0x427a6453u, "names of the models");
    const RaceSimulation sim(game_dir, drag_setup(1206));
    const auto totaled = [&](float impulse, CrashInto into) {
        Vehicle car = *sim.racer(0).vehicle;
        DragRace drag = sim.drag()->with_player(car);
        drag.impact(0, impulse, into);
        check(!drag.car(0).hit_car || into == CrashInto::Car, "only a car counts as a car");
        return drag.car(0).status == kDragTotaled;
    };
    check(!totaled(14.9f, CrashInto::Train) && totaled(15, CrashInto::Train), "train: from 15 on");
    check(totaled(20, CrashInto::Train), "20 is enough at a train");
    for (const CrashInto into : {CrashInto::Wall, CrashInto::Car}) {
        check(!totaled(20, into) && !totaled(34.9f, into), "wall and car: not below 35");
        check(totaled(35, into), "wall and car: from 35 on");
    }
}

NFSU_TEST_DATA(drag_ai_race) {
    const Fpu24 fpu;
    for (const int track : kDragTracks) {
        RaceSetup setup = drag_setup(track);
        setup.autodrive = true;
        RaceSimulation sim(game_dir, setup);
        for (int i = 0; i < 60 * 90 && sim.race().state() != RaceState::Finished; ++i) sim.update(kDt);
        int home = 0, out = 0;
        std::printf("     %d:", track);
        for (size_t i = 0; i < sim.racer_count(); ++i) {
            const RacerStatus& r = sim.race().racer(i);
            const DragCar& c = sim.drag()->car(i);
            home += r.finished && !r.retired;
            out += r.retired != 0;
            std::printf(" [%d. %.2f s, %d/%d, %.0f km/h, Hitze %.2f%s%s]", r.finish_place, r.finish_time, c.perfect,
                        c.shifts, c.top_speed * 3.6f, sim.racer(i).vehicle->engine_heat(), r.retired ? " raus " : "",
                        r.retired ? std::to_string(r.retired).c_str() : "");
        }
        std::printf(" Wände %d, Autos %d\n", sim.wall_contacts(), sim.car_contacts());
        check(home == 4, std::to_string(track) + ": " + std::to_string(home) + " Autos im Ziel, " +
                             std::to_string(out) + " ausgeschieden");
    }
}

// EventDesc +0x148 is the row of 0x6b7c20 (0x4b5f73, 0x422523): four drags of the career hold their opponents back.
NFSU_TEST_DATA(drag_event_pedal_limit) {
    const Fpu24 fpu;
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CareerEvent> events = load_career_events(frontb);
    const std::vector<CarPreset> presets = load_car_presets(frontb);
    std::vector<uint32_t> held_back;
    for (const CareerEvent& e : events)
        if (e.pedal_limit_row != 2) held_back.push_back(e.id);
    check(held_back == std::vector<uint32_t>{4, 9, 11, 17}, "only the drags 4, 9, 11 and 17 limit the pedal");

    for (const auto& [id, limit] : {std::pair{4u, 0.93f}, std::pair{21u, 1.0f}}) {
        const CareerEvent* e = find_career_event(events, id);
        check(e != nullptr, "event " + std::to_string(id));
        if (!e) continue;
        RaceSetup setup = career_race_setup(CareerRun(*e, 1, career_entrants(*e, "GOLF", presets)), {});
        setup.autodrive = true;
        RaceSimulation sim(game_dir, setup);
        float hardest = 0;
        for (int i = 0; i < 60 * 90 && sim.race().state() != RaceState::Finished; ++i) {
            sim.update(kDt);
            if (sim.race().state() != RaceState::Running) continue;
            for (size_t k = 1; k < sim.racer_count(); ++k)
                hardest = std::max(hardest, sim.racer(k).last_controls.throttle);
        }
        bool home = true;
        for (size_t k = 1; k < sim.racer_count(); ++k)
            home = home && sim.race().racer(k).finished && !sim.race().racer(k).retired;
        check(hardest == limit && home, "event " + std::to_string(id) + ": opponents press the pedal to " +
                                            std::to_string(hardest) + " at most and reach the finish");
    }
}

// Slow motion (#4007): at factor 0.4 the car still moves in every picture, not only in every second or third.
NFSU_TEST_DATA(simulation_slow_motion) {
    const Fpu24 fpu;
    RaceSetup setup;
    setup.track_id = 1201;
    setup.mode = DriveMode::Drag;
    setup.autodrive = true;
    RaceSimulation sim(game_dir, setup);
    for (int step = 0; step < 60 * 8; ++step) sim.update(1.0f / 60.0f);
    int standing = 0;
    for (int frame = 0; frame < 60; ++frame) {
        const Vec3 before = sim.racer(0).vehicle->position();
        sim.update(1.0f / 60.0f * 0.4f, 0.4f);
        const Vec3 after = sim.racer(0).vehicle->position();
        standing += before.x == after.x && before.y == after.y && before.z == after.z;
    }
    check(standing == 0, "pictures without movement in slow motion: " + std::to_string(standing) + " of 60");
}
