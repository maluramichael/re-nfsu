// core/sim_math.h gives the same bits on every platform (NFS-4047). Runs without game data, so the CI checks Windows
// and macOS against the same numbers.
#include "core/sim_math.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <string>

#include "check.h"
#include "fpu24.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

uint32_t bits(float f) {
    uint32_t b = 0;
    std::memcpy(&b, &f, sizeof(b));
    return b;
}

struct Random {
    uint32_t state = 1;
    float next(float range) {  // -range .. range
        state = state * 1664525u + 1013904223u;
        return ((float(state >> 8) / 16777216.0f) * 2.0f - 1.0f) * range;
    }
};

template <class F>
uint32_t hash_of(float range, F f) {
    Random random;
    uint32_t h = 2166136261u;
    for (int i = 0; i < 300000; ++i) {
        const float a = random.next(range);
        const float b = random.next(range);
        h = (h ^ bits(f(a, b))) * 16777619u;
    }
    return h;
}

void same(const char* name, uint32_t got, uint32_t expected) {
    char text[80];
    std::snprintf(text, sizeof(text), "%s: hash 0x%08x, expected 0x%08x", name, got, expected);
    check(got == expected, text);
}

void all_functions() {
    same("sin", hash_of(7.0f, [](float a, float) { return sim::sin(a); }), 0x0439f924u);
    same("cos", hash_of(7.0f, [](float a, float) { return sim::cos(a); }), 0xf66c21d8u);
    same("tan", hash_of(7.0f, [](float a, float) { return sim::tan(a); }), 0x0c7623f6u);
    same("atan2", hash_of(60.0f, [](float a, float b) { return sim::atan2(a, b); }), 0x8dcf8827u);
    same("asin", hash_of(1.0f, [](float a, float) { return sim::asin(a); }), 0xeaebdf7au);
    same("hypot", hash_of(60.0f, [](float a, float b) { return sim::hypot(a, b); }), 0x92b13552u);
}

}  // namespace

NFSU_TEST(sim_math_same_bits_everywhere) {
    all_functions();
    const Fpu24 fpu;  // as in the game after Direct3D has started
    all_functions();
}

NFSU_TEST(sim_math_special_values) {
    const float pi = 3.14159265f;
    check(sim::atan2(0.0f, 0.0f) == 0.0f && sim::atan2(0.0f, -1.0f) == pi && sim::atan2(-0.0f, -1.0f) == -pi,
          "atan2 on the x axis");
    check(sim::atan2(1.0f, 0.0f) == pi / 2 && sim::atan2(-1.0f, 0.0f) == -pi / 2, "atan2 on the y axis");
    check(sim::asin(1.0f) == pi / 2 && sim::asin(-1.0f) == -pi / 2 && sim::asin(0.0f) == 0.0f, "asin at the ends");
    check(sim::sin(0.0f) == 0.0f && sim::cos(0.0f) == 1.0f && sim::tan(0.0f) == 0.0f, "angle 0");
    const float inf = HUGE_VALF;
    check(std::isnan(sim::sin(inf)) && std::isnan(sim::cos(inf)) && std::isnan(sim::atan2(std::nanf(""), 1.0f)),
          "infinity and NaN give NaN");
}

// Nobody brings the functions of the runtime back into the simulation.
NFSU_TEST(sim_math_used_by_the_simulation) {
    const std::regex runtime(R"(std::(sin|cos|tan|atan|atan2|asin|acos|hypot|pow|exp|log|cbrt)f?\()");
    const std::filesystem::path engine = std::filesystem::path(NFSU_TESTS_DIR).parent_path() / "engine";
    int files = 0;
    std::string found;
    for (const char* part : {"game", "physics", "autopilot"})
        for (const auto& entry : std::filesystem::directory_iterator(engine / part)) {
            std::ifstream in(entry.path());
            ++files;
            int number = 0;
            for (std::string line; std::getline(in, line);) {
                ++number;
                if (std::regex_search(line, runtime))
                    found += " " + entry.path().filename().string() + ":" + std::to_string(number);
            }
        }
    check(files > 20 && found.empty(), "engine/game, engine/physics and engine/autopilot use core/sim_math.h:" + found);
}
