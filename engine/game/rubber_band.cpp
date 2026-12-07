#include "game/rubber_band.h"

#include <algorithm>
#include <stdexcept>
#include <string>

#include "assets/chunk.h"
#include "physics/dynamics_tables.h"

namespace nfsu {
namespace {

constexpr uint32_t kTuningChunk = 0x34b00;
// Stellen in der Tabelle (Adresse - 0x779c78) / 4.
constexpr size_t kCurvesSkill0 = 0;   // 0x779c78: 4 Kurven zu 11 Punkten (x Meter, y Skalenanteil)
constexpr size_t kCurvesSkill9 = 88;  // 0x779dd8
constexpr size_t kCurveStride = 22;   // 0x58 Byte
constexpr size_t kPlaceSkill0 = 176;  // 0x779f38: 16 floats
constexpr size_t kPlaceSkill9 = 192;  // 0x779f78
constexpr size_t kRecords = 224;      // 0x779ff8: Satz je Können, 0x54 Byte
constexpr size_t kRecordStride = 21;
constexpr size_t kNeutralSeconds = 19;  // Satz +0x4c
constexpr float kSpeedGain = -0.005f;   // 0x6b7754
constexpr float kGapSoftening = 0.01f;  // 0x6b7758
constexpr float kSpeedClamp = 0.05f;    // 0x6b775c
constexpr float kNinth = 1.0f / 9.0f;   // 0x6ccb88
constexpr float kGapLimit = 100000.0f;  // [522] = 0x77a4a0
constexpr int kLapThreshold = 4;        // 0x70077c = {0, 4}

}  // namespace

RacerAiTuning load_racer_ai_tuning(const ChunkFile& globalb) {
    for (const Chunk& c : globalb.top_level()) {
        if (c.id != kTuningChunk) continue;
        RacerAiTuning t;
        if (c.payload.size < t.v.size() * 4)
            throw std::runtime_error(globalb.name() + ": Chunk 0x34b00 hat nur " + std::to_string(c.payload.size) +
                                     " Byte");
        for (size_t i = 0; i < t.v.size(); ++i) t.v[i] = c.payload.read<float>(i * 4);
        return t;
    }
    throw std::runtime_error(globalb.name() + ": kein RacerAITuning-Chunk 0x34b00");
}

float rubber_band_scale(const RacerAiTuning& t, const RubberBandInput& in) {
    const int skill = std::max(in.skill, 0);  // ((uVar5 < 1) - 1) & uVar5
    const float neutral = t.v[kRecords + size_t(std::min(skill, 9)) * kRecordStride + kNeutralSeconds];
    if (in.race_seconds < neutral) return 1.0f;
    const float d = in.gap_m;
    if (!(d < kGapLimit)) return 1.0f;

    const int lap_part = (!in.open_route && in.laps >= kLapThreshold) ? 1 : 0;
    const int k = lap_part * 2 + ((in.traffic_level == 2 || in.traffic_level == 3) ? 1 : 0);
    const float(*a)[2] = reinterpret_cast<const float(*)[2]>(&t.v[kCurvesSkill0 + size_t(k) * kCurveStride]);
    const float(*b)[2] = reinterpret_cast<const float(*)[2]>(&t.v[kCurvesSkill9 + size_t(k) * kCurveStride]);
    const float ya = dyn::PairTable{11, a}(d);  // LinearTable::Lookup 0x583f20
    const float yb = dyn::PairTable{11, b}(d);
    const float slope = (yb - ya) * kNinth;
    float out1 = ya + slope * float(skill);
    float speed_term = (in.speed_ai - in.speed_player) * kSpeedGain / (kGapSoftening * d * d + 1.0f);
    speed_term = std::clamp(speed_term, -kSpeedClamp, kSpeedClamp);
    out1 += speed_term;

    int i = in.place_player - in.place_ai;
    i += i < 0 ? 8 : 7;
    i = std::clamp(i, 0, 15);
    const float pa = t.v[kPlaceSkill0 + size_t(i)], pb = t.v[kPlaceSkill9 + size_t(i)];
    const float pslope = (pb - pa) * kNinth;
    const float out2 = pa + pslope * float(skill);
    return in.strength * out2 + 1.0f + out1;
}

}  // namespace nfsu
