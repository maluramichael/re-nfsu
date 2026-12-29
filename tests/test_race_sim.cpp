// Integration: Rennen ohne Grafik mit Fahrphysik (vehicle), Kollision (collision), Rennablauf und KI (race).
// Alle Autos fahren per KI (Spieler mit autodrive) und müssen ins Ziel kommen.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"
#include "physics/car_info.h"
#include "physics/ground.h"
#include "physics/vehicle.h"
#include "scene/camera_jump.h"
#include "scene/chase_camera.h"
#include "straight_road.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

struct SimResult {
    std::vector<double> finish;  // je Teilnehmer, 0 = nicht im Ziel
    std::vector<int> resets;
    int laps_counted = 0;
    double time = 0;
    int walls = 0;
    int cars = 0;
};

SimResult run_race(const std::string& game_dir, int track, int laps, double limit) {
    RaceSetup setup;
    setup.track_id = track;
    setup.laps = laps;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    SimResult r;
    r.finish.assign(sim.racer_count(), 0);
    r.resets.assign(sim.racer_count(), 0);
    const float dt = RaceSimulation::kStep;
    double next_log = 30;
    while (r.time < limit && sim.race().state() != RaceState::Finished) {
        sim.update(dt);
        r.time += dt;
        for (const RaceEvent& e : sim.take_events()) {
            if (e.type == RaceEventType::Finished) r.finish[size_t(e.racer)] = e.time;
            if (e.type == RaceEventType::Reset && r.time > 0) ++r.resets[size_t(e.racer)];
            if (e.type == RaceEventType::LapCompleted) ++r.laps_counted;
        }
        if (r.time >= next_log) {
            next_log += 30;
            std::printf("     %d t=%3.0f s:", track, r.time);
            for (size_t i = 0; i < sim.racer_count(); ++i)
                std::printf(" %s %.1f%%/%.0fkmh", sim.racer(i).car.c_str(), sim.race().racer(i).percent,
                            sim.racer(i).vehicle->speed() * 3.6f);
            std::printf("\n");
        }
    }
    r.walls = sim.wall_contacts();
    r.cars = sim.car_contacts();
    return r;
}

void report(int track, const SimResult& r, size_t n) {
    for (size_t i = 0; i < n; ++i)
        std::printf("     %d Teilnehmer %u: Ziel %.1f s, %d Rücksetzungen\n", track, unsigned(i), r.finish[i],
                    r.resets[i]);
    std::printf("     %d: %.0f s simuliert, %d Wandkontakte, %d Autokontakte, %d Runden gezählt\n", track, r.time,
                r.walls, r.cars, r.laps_counted);
}

}  // namespace

NFSU_TEST_DATA(race_sim_1001_circuit) {
    const SimResult r = run_race(game_dir, 1001, 1, 600);
    report(1001, r, r.finish.size());
    int finished = 0, resets = 0;
    for (size_t i = 0; i < r.finish.size(); ++i) finished += r.finish[i] > 0, resets += r.resets[i];
    check(finished == int(r.finish.size()),
          "1001: alle " + std::to_string(r.finish.size()) + " Autos im Ziel (" + std::to_string(finished) + ")");
    check(r.laps_counted >= int(r.finish.size()), "1001: Runden gezählt (" + std::to_string(r.laps_counted) + ")");
    check(r.walls > 0, "1001: Wände wirken (" + std::to_string(r.walls) + " Kontakte)");
    check(resets <= 8, "1001: höchstens 8 Rücksetzungen (" + std::to_string(resets) + ")");
}

NFSU_TEST_DATA(race_sim_1102_sprint) {
    const SimResult r = run_race(game_dir, 1102, 1, 600);
    report(1102, r, r.finish.size());
    int finished = 0;
    for (double f : r.finish) finished += f > 0;
    check(finished == int(r.finish.size()), "1102: alle Autos im Ziel (" + std::to_string(finished) + ")");
}

namespace {

// Countdown with the throttle tapped like on a keyboard (every release frees the car from the momentum hold of 0x477e09
// for 0.4..0.55 s): no car may move until GO, and the player's car drives off afterwards.
void countdown_hold(const std::string& game_dir, int track, DriveMode mode) {
    RaceSetup setup;
    setup.track_id = track;
    setup.player_car = "INTEGRA";
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    setup.mode = mode;
    RaceSimulation sim(game_dir, setup);
    std::vector<Vec3> start(sim.racer_count());
    for (size_t i = 0; i < start.size(); ++i) start[i] = sim.state_of(i).position;
    VehicleControls gas;
    float moved = 0;
    for (int frame = 0; sim.race().state() == RaceState::Countdown && frame < 600; ++frame) {
        gas.throttle = (frame / 20) % 2 == 0 ? 1.0f : 0.0f;
        sim.set_player_controls(gas);
        sim.update(RaceSimulation::kStep);
        for (size_t i = 0; sim.race().state() == RaceState::Countdown && i < sim.racer_count(); ++i) {
            const Vec3 d = sim.state_of(i).position - start[i];
            moved = std::fmax(moved, std::sqrt(dot(d, d)));
        }
    }
    check(moved < 0.1f, std::to_string(track) + ": no car moves in the countdown (" + std::to_string(moved) + " m)");
    gas.throttle = 1;
    sim.set_player_controls(gas);
    for (int i = 0; i < 180; ++i) sim.update(RaceSimulation::kStep);
    const float speed = sim.racer(0).vehicle->speed();
    check(speed > 5.0f, std::to_string(track) + ": drives off after GO (" + std::to_string(speed) + " m/s)");
}

}  // namespace

NFSU_TEST_DATA(race_sim_countdown_hold) {
    countdown_hold(game_dir, 1003, DriveMode::Street);
    countdown_hold(game_dir, 1201, DriveMode::Drag);
    countdown_hold(game_dir, 1302, DriveMode::Drift);
}

NFSU_TEST_DATA(race_sim_ai_nitrous) {
    // Mit Stufe 3 haben alle Autos Nitro; die KI zündet nach der Wartezeit ihres Könnens (35 s bei Können 0).
    RaceSetup setup;
    setup.track_id = 1001;
    setup.tune = 3;
    setup.ai_skill = 0;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    int fired = 0;
    for (int i = 0; i < 60 * 50; ++i) sim.update(1.0f / 60.0f);
    for (size_t i = 1; i < sim.racer_count(); ++i) {
        const Vehicle& v = *sim.racer(i).vehicle;
        if (v.nitrous_left() < v.nitrous_total() - 0.5f) ++fired;
    }
    check(fired >= 2, "KI-Nitro: " + std::to_string(fired) + " von 3 Gegnern haben nach 50 s gezündet");
}

NFSU_TEST_DATA(vehicle_collide_cars) {
    // Auffahren: RX7 mit Fahrt von hinten auf ein stehendes RX7. Nach dem Stoß (0x46bae0, Stoßzahl 0.1, gleiche
    // Stoßmasse) fahren beide fast gleich schnell, der Schwerpunkt behält die Fahrt, die Quader überlappen nicht mehr.
    FlatGround flat(0);
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const CarInfo& rx7 = find_car_info(infos, "RX7");
    Vehicle front(rx7, flat), back(rx7, flat);
    front.reset({10, 0, 0}, 0);
    back.reset({0, 0, 0}, 0);
    VehicleControls gas;
    gas.throttle = 1;
    for (int i = 0; i < 240 && back.position().x < 10.0f - rx7.dimensions.x + 0.2f; ++i) back.step(gas, 1.0f / 60.0f);
    const float v0 = back.velocity().x;
    const bool hit = Vehicle::collide(back, front);
    const float vb = back.velocity().x, vf = front.velocity().x;
    check(hit && v0 > 3, "collide: Autos berühren sich (" + std::to_string(v0) + " m/s)");
    check(vf > 0.4f * v0 && vb < 0.6f * v0 && std::fabs((vb + vf) - v0) < 0.15f * v0,
          "collide: Fahrt geht auf das vordere Auto über (hinten " + std::to_string(vb) + ", vorn " +
              std::to_string(vf) + ")");
    check(!Vehicle::collide(back, front) || front.position().x - back.position().x > 4.0f,
          "collide: nach dem Auseinanderschieben keine Überlappung");
}

NFSU_TEST_DATA(vehicle_crash_camera) {
    // Frontal auf ein stehendes Auto nach 6 s Vollgas: der Stoßbetrag aus collide geht an die Crashkamera
    // (0x465d00: ab 30 verunfallt, ab 35 Sonderkamera 6).
    FlatGround flat(0);
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const CarInfo& rx7 = find_car_info(infos, "RX7");
    Vehicle a(rx7, flat), b(rx7, flat);
    a.reset({0, 0, 0}, 0);
    VehicleControls gas;
    gas.throttle = 1;
    for (int i = 0; i < 360; ++i) a.step(gas, 1.0f / 60.0f);
    b.reset({a.position().x + rx7.dimensions.x - 0.2f, 0, 0}, 3.14159265f);
    float j = 0;
    const bool hit = Vehicle::collide(a, b, &j);
    JumpCamera cam;
    cam.set_road(nfsu::test::straight_road);
    const bool started = cam.on_vehicle_impact(j, chase_target_of(a), nullptr, nullptr);
    check(hit && j > 0, "Crash: Stoß " + std::to_string(j) + " bei " + std::to_string(a.speed()) + " m/s danach");
    check(started == (j >= 35.0f) && cam.crashed() == (j >= 30.0f),
          std::string("Crash: Kamera ") + (started ? "startet" : "bleibt") + ", verunfallt " +
              (cam.crashed() ? "ja" : "nein"));
}

NFSU_TEST_DATA(vehicle_resolve_contact) {
    // Wandkontakt von außen: Auto fährt mit 10 m/s in +x gegen eine Wand mit Normale -x.
    FlatGround flat(0);
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    Vehicle v(find_car_info(infos, "RX7"), flat);
    v.reset({0, 0, 0}, 0);
    VehicleControls gas;
    gas.throttle = 1;
    for (int i = 0; i < 120; ++i) v.step(gas, 1.0f / 60.0f);
    const float x = v.position().x;
    const float vx = v.velocity().x;
    v.resolve_contact({-1, 0, 0}, 0.2f);
    check(std::fabs(v.position().x - (x - 0.2f)) < 1e-4f, "resolve_contact schiebt um die Tiefe heraus");
    check(vx > 5 && v.velocity().x < 0 && v.velocity().x > -0.3f * vx, "resolve_contact nimmt Fahrt in die Wand weg");
}

// Which end a contact belongs to (0x44ecd0): ahead is the way the car moves, or where it points while it stands.
NFSU_TEST_DATA(vehicle_end_touches) {
    FlatGround flat(0);
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const CarInfo& info = find_car_info(infos, "RX7");
    const float half = info.dimensions.y * 0.5f;
    const auto touch = [&](Vec3 at, float speed = 0) {
        Vehicle v(info, flat);
        v.reset({0, 0, 0}, 0, speed);
        v.resolve_contact({at.x > 0 ? -1.0f : 1.0f, 0, 0}, 0.01f, &at);
        const EndTouches t = v.take_end_touches();
        const EndTouches again = v.take_end_touches();
        check(!again.front && !again.rear, "a touch is taken once");
        return std::string(t.front ? "front" : "") + (t.rear ? "rear" : "");
    };
    check(touch({2, 0, 0}) == "front" && touch({-2, 0, 0}) == "rear", "both ends");
    check(touch({2, half * 0.94f, 0}) == "front" && touch({2, half * 0.96f, 0}).empty(), "95 % of the width");
    check(touch({2, 0, 0}, 10) == "front", "also while it drives");

    Vehicle a(info, flat), b(info, flat);
    a.reset({0, 0, 0}, 0);
    b.reset({info.dimensions.x - 0.1f, 0, 0}, 0);
    check(Vehicle::collide(a, b), "two cars touch");
    check(a.take_end_touches().front && b.take_end_touches().rear, "each of them notes its own end");
}
