// The race simulation has to come out bit for bit the same on Windows (x86, x87 unit at 24 bits as in the game) and
// macOS (arm64), NFS-4047, docs/race/same-on-all-platforms.md.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <string>

#include "check.h"
#include "fpu24.h"
#include "game/race_simulation.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

struct BitHash {
    uint32_t value = 2166136261u;  // FNV-1a over the bits
    void add(uint32_t bits) {
        for (int i = 0; i < 4; ++i) value = (value ^ ((bits >> (8 * i)) & 0xffu)) * 16777619u;
    }
    void add(float f) {
        uint32_t bits = 0;
        std::memcpy(&bits, &f, sizeof(bits));
        add(bits);
    }
    void add(double d) { add(float(d)); }
    void add(Vec3 v) {
        add(v.x);
        add(v.y);
        add(v.z);
    }
};

struct RaceHash {
    uint32_t cars = 0;
    int resets = 0;
    int style = 0;
    bool finished = false;
};

// Drives one race to the end of the style count. NFSU_TEST_STATE_TRACE=<folder> writes the bits of every car in every
// step to <folder>/<name>.txt: compare the files of two machines to find the first step that differs.
RaceHash drive(const std::string& game_dir, const RaceSetup& setup, const std::string& name) {
    RaceSimulation sim(game_dir, setup);
    std::ofstream out;
    if (const char* folder = std::getenv("NFSU_TEST_STATE_TRACE"))
        out.open(std::string(folder) + "/" + name + ".txt", std::ios::binary);
    out << std::setprecision(9);
    BitHash all;
    RaceHash r;
    for (int step = 0; step < 60 * 400 && !sim.style().finished(); ++step) {
        sim.update(RaceSimulation::kStep);
        for (const RaceEvent& e : sim.take_events()) r.resets += e.type == RaceEventType::Reset;
        all.add(sim.race().race_time());
        for (size_t i = 0; i < sim.racer_count(); ++i) {
            const VehicleState s = sim.state_of(i);
            all.add(s.position);
            all.add(s.velocity);
            all.add(s.forward);
            all.add(sim.race().racer(i).finish_time);
            if (out.is_open()) {
                out << step << ' ' << i;
                for (const Vec3& v : {s.position, s.velocity, s.forward}) out << ' ' << v.x << ' ' << v.y << ' ' << v.z;
                out << '\n';
            }
        }
    }
    r.cars = all.value;
    r.style = sim.style().total();
    r.finished = sim.style().finished();
    return r;
}

struct Expected {
    int track;
    bool reverse;
    int traffic;
    StreetPropsMode props;
    uint32_t cars;
    int resets;
    int style;
};

void compare(const std::string& game_dir) {
    for (const Expected& e : {Expected{1102, false, 0, StreetPropsMode::Off, 0x7a488dceu, 1, 250},
                              Expected{1102, true, 0, StreetPropsMode::Off, 0x95390178u, 0, 200},
                              Expected{1102, false, 1, StreetPropsMode::Off, 0x6f14222bu, 1, 550},
                              Expected{1001, false, 1, StreetPropsMode::Off, 0x4a4a47cbu, 0, 494},
                              Expected{1102, false, 0, StreetPropsMode::Original, 0x881420adu, 1, 250},
                              Expected{1102, true, 0, StreetPropsMode::Original, 0x67409854u, 0, 200},
                              Expected{1102, false, 1, StreetPropsMode::Original, 0x03012a8au, 1, 1250},
                              Expected{1001, false, 1, StreetPropsMode::Original, 0x573e8ef6u, 0, 493}}) {
        RaceSetup setup;
        setup.track_id = e.track;
        setup.reverse = e.reverse;
        setup.laps = 1;
        setup.autodrive = true;
        setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
        setup.traffic_level = e.traffic;
        setup.street_props = e.props;
        const std::string name = std::to_string(e.track) + (e.reverse ? "r" : "") + "-traffic" +
                                 std::to_string(e.traffic) + (e.props == StreetPropsMode::Off ? "" : "-props");
        const RaceHash r = drive(game_dir, setup, name);
        char got[120];
        std::snprintf(got, sizeof(got), ": hash 0x%08x, %d resets, style %d", r.cars, r.resets, r.style);
        check(r.finished && r.cars == e.cars && r.resets == e.resets && r.style == e.style, name + got);
    }
}

}  // namespace

NFSU_TEST_DATA(race_same_everywhere) {
    const Fpu24 fpu;
    compare(game_dir);
}
