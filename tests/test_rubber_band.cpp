// Gummiband 0x44bd10 / 0x44c010 mit RacerAITuning (Chunk 0x34b00). Erwartete Kurvenwerte aus Caliko06
// docs/re/rivals.md Abschnitt 3 (Kurve 0, Können 0: d = -900 -> +0.13, 0 -> +0.004, +640 -> -0.5; Können 9:
// +0.18 / +0.044 / -0.3).
#include <cmath>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "game/rubber_band.h"

using namespace nfsu;
using nfsu::test::check;

NFSU_TEST_DATA(rubber_band_tuning) {
    const RacerAiTuning t = load_racer_ai_tuning(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    check(std::fabs(t.period() - 0.3f) < 1e-6f && t.v[522] == 100000.0f,
          "RacerAITuning: Takt 0.3 s, Grenze 100000 (0x77a49c, 0x77a4a0)");

    RubberBandInput in;
    in.race_seconds = 100;
    auto curve = [&](int skill, float d) {
        in.skill = skill;
        in.gap_m = d;
        const float place = t.v[176 + 7] + (t.v[192 + 7] - t.v[176 + 7]) / 9.0f * float(skill);  // gleicher Platz
        return rubber_band_scale(t, in) - 1.0f - place;
    };
    const float c0[3] = {curve(0, -900), curve(0, 0), curve(0, 640)};
    const float c9[3] = {curve(9, -900), curve(9, 0), curve(9, 640)};
    auto nearby = [](float a, float b) { return std::fabs(a - b) < 0.006f; };
    check(nearby(c0[0], 0.13f) && nearby(c0[1], 0.004f) && nearby(c0[2], -0.5f),
          "Kurve 0 Können 0: " + std::to_string(c0[0]) + " / " + std::to_string(c0[1]) + " / " + std::to_string(c0[2]));
    check(nearby(c9[0], 0.18f) && nearby(c9[1], 0.044f) && nearby(c9[2], -0.3f),
          "Kurve 0 Können 9: " + std::to_string(c9[0]) + " / " + std::to_string(c9[1]) + " / " + std::to_string(c9[2]));
    in.skill = 4;
    in.race_seconds = 1;
    check(rubber_band_scale(t, in) == 1.0f, "neutral in den ersten Sekunden (Satz +0x4c)");
    check(
        t.nitro_wait(0) == 35.0f && t.nitro_wait(9) == 30.0f,
        "Nitro-Wartezeit der KI: " + std::to_string(t.nitro_wait(0)) + " / " + std::to_string(t.nitro_wait(9)) + " s");
}
