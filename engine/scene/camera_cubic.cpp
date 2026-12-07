#include "scene/camera_cubic.h"

namespace nfsu {
namespace {

// tTable<CubicPovData>: je Ansicht 2 Einträge zu 32 floats (8 Vierergruppen v0..v7). Adressen aus der
// Zeigertabelle 0x705c70 (Schrittweite 20: Anzahl 2, Minimum 0, Maximum 1, Skala 1, Zeiger).
// Werte aus dem Speicherabbild (in zwei Abbildern gleich).
using PovRow = std::array<std::array<float, 4>, 8>;
struct PovTable {
    PovRow entry[2];
};

// Ansicht 0 (fern): 0x6fbf30; Ansicht 4 (hoch) hat dieselben Zahlen bei 0x6fc030.
constexpr PovTable kFarChase = {{
    {{{200, 1.5f, 0.5f, 1},
      {-0.25f, 0, 0, 0},
      {-2.5f, -1, -1, 0},
      {2, 1, 1, 0},
      {-0.1f, 0, 0, 0},
      {-2, 0, -1, 0},
      {2, 0, 1, 0},
      {0.5f, 0.5f, 0.7f, 0}}},
    {{{100, 0.5f, 0.2f, 0.5f},
      {-0.05f, 0, 0, 0},
      {-0.5f, -1, -1, 0},
      {0.5f, 1, 1, 0},
      {-0.02f, 0, 0, 0},
      {-0.5f, 0, -1, 0},
      {0.5f, 0, 1, 0},
      {0.1f, 0.1f, 0.4f, 0}}},
}};
// Ansicht 1 (nah): 0x6fc130.
constexpr PovTable kNearChase = {{
    {{{150, 1.5f, 0.5f, 1},
      {-0.2f, 0, 0, 0},
      {-2, -1, -1, 0},
      {1.5f, 1, 1, 0},
      {-0.1f, 0, 0, 0},
      {-2, 0, -1, 0},
      {2, 0, 1, 0},
      {0.5f, 0.5f, 0.7f, 0}}},
    {{{50, 0.5f, 0.2f, 0.5f},
      {-0.05f, 0, 0, 0},
      {-0.5f, -1, -1, 0},
      {0.5f, 1, 1, 0},
      {-0.02f, 0, 0, 0},
      {-0.5f, 0, -1, 0},
      {0.5f, 0, 1, 0},
      {0.1f, 0.1f, 0.3f, 0}}},
}};
// Ansicht 2: 0x6fc230. Alle Dauern 0: das Auge sitzt fest am Auto.
constexpr PovTable kHood = {{
    {{{50, 0, 0, 1}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}},
    {{{50, 0, 0, 0.5f},
      {0, 0, 0, 0},
      {0, 0, 0, 0},
      {0, 0, 0, 0},
      {0, 0, 0, 0},
      {0, 0, 0, 0},
      {0, 0, 0, 0},
      {0, 0, 0, 0}}},
}};
// Ansicht 3: 0x6fc330.
constexpr PovTable kBumper = {{
    {{{40, 0, 0, 1}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}},
    {{{40, 0, 0, 0.5f},
      {0, 0, 0, 0},
      {0, 0, 0, 0},
      {0, 0, 0, 0},
      {0, 0, 0, 0},
      {0, 0, 0, 0},
      {0, 0, 0, 0},
      {0, 0, 0, 0}}},
}};

const PovTable& table_for(int pov) {
    switch (pov) {
        case 1:
            return kNearChase;
        case 2:
            return kHood;
        case 3:
            return kBumper;
        default:
            return kFarChase;  // 0 und 4
    }
}

Vec3 xyz(const std::array<float, 4>& v) {
    return {v[0], v[1], v[2]};
}

}  // namespace

void CubicAxis::set_target(float v) {
    target = v;
    if (v != value) state = Retarget;
}

void CubicAxis::snap() {
    value = target;
    rate = target_rate;
    state = Idle;
}

void CubicAxis::step(float dt) {
    if (state == Idle) return;
    if (state == Retarget) {
        t_ = 0;
        if (!retarget_each_frame) state = Running;
        // Hermite von (value, rate) nach (target, target_rate), 0x593d86..0x593db5 (0x6cc7ac = 3.0).
        const float delta = target - value;
        c_ = rate;
        d_ = value;
        a_ = (target_rate + rate) - (delta + delta);
        b_ = (delta * 3.0f - target_rate) - (rate + rate);
    }
    if (duration <= 1e-5f)  // 0x6ccb7c
        t_ = 1.0f;
    else
        t_ = dt / duration + t_;
    if (t_ < t_end) {
        const float t = t_;
        value = ((t * a_ + b_) * t + c_) * t + d_;
        rate = (b_ + b_ + t * a_ * 3.0f) * t + c_;
    } else {
        state = Idle;
        if (1.0f <= t_end) {
            value = target;
            rate = target_rate;
        }
    }
}

CubicPovTuning cubic_pov_tuning(int pov, float x) {
    const PovTable& table = table_for(pov);
    // 0x48ead0: Index = ftol((x - min) * scale), Bruchteil über Float_Truncate; Grenzen kopieren den Eintrag.
    PovRow row;
    const float pos = x;  // (x - 0) * 1
    const int index = static_cast<int>(pos);
    if (index < 0) {
        row = table.entry[0];
    } else if (index >= 1) {
        row = table.entry[1];
    } else {
        float frac = pos - static_cast<float>(index);
        // 0x48ad90: (1 - f) * a + f * b für alle 32 Werte.
        for (size_t i = 0; i < 8; ++i)
            for (size_t k = 0; k < 4; ++k)
                row[i][k] = (1.0f - frac) * table.entry[0][i][k] + frac * table.entry[1][i][k];
    }
    CubicPovTuning t;
    t.noise_gain = row[0][0];
    t.eye_time = row[0][1];
    t.target_time = row[0][2];
    t.fov_time = row[0][3];
    t.eye_accel_gain = xyz(row[1]);
    t.eye_offset_min = xyz(row[2]);
    t.eye_offset_max = xyz(row[3]);
    t.target_accel_gain = xyz(row[4]);
    t.target_offset_min = xyz(row[5]);
    t.target_offset_max = xyz(row[6]);
    t.look_time = xyz(row[7]);
    return t;
}

void Vec3Average::record(Vec3 v) {
    if (filled_ < kSize) ++filled_;
    // Ältesten Platz aus der Summe nehmen, neuen eintragen, durch die Zahl gefüllter Plätze teilen.
    Vec3& slot = ring_[static_cast<size_t>(index_)];
    sum_ = sum_ - slot;
    sum_ = v + sum_;
    slot = v;
    const float inv = 1.0f / static_cast<float>(filled_);
    average_ = sum_ * inv;
    if (++index_ >= kSize) index_ = 0;
}

}  // namespace nfsu
