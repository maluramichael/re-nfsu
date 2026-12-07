#include "game/drift_scoring.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "assets/chunk.h"
#include "game/rubber_band.h"

namespace nfsu {
namespace {

constexpr uint32_t kStyleChunk = 0x34a07;
constexpr size_t kStyleRow = 0x20;

// Tempo in m/s je Leistungsklasse: Startschwelle 0x6b7880 (ohne gültige Drift oder beim Gegendrehen) und
// Laufschwelle 0x6b7890.
constexpr float kStartSpeed[4] = {15.277779f, 13.944445f, 12.777778f, 10.083333f};
constexpr float kRunSpeed[4] = {12.5f, 11.111112f, 9.722222f, 8.333334f};
constexpr float kIntensitySpeed = 10.083333f;            // 0x6b788c
constexpr float kMinSlip = 5.0f * 3.14159265f / 180.0f;  // DegToRad(0x6b7908)
constexpr float kCounterYaw = 0.1f;                      // 0x6b790c
// Punkte der laufenden Drift, ab denen der Multiplikator steigt, je Klasse und Stufe (0x6b78a0).
constexpr int kStepPoints[4][4] = {
    {350, 1400, 4200, 11200}, {300, 1200, 3600, 9600}, {250, 1000, 3000, 8000}, {200, 800, 2400, 6400}};
// 0x6b7934: Hysterese h = T[0], T[1] = 0, Tempo je Multiplikator T[2..5].
constexpr float kMultSpeed[6] = {1.388889f, 0, 8.333334f, 11.111112f, 13.888889f, 16.666668f};
constexpr float kMultHold = 1.5f;          // 0x6b791c
constexpr float kCollisionCancel = 0.2f;   // 0x6b7910
constexpr float kCollisionWindow = 0.5f;   // 0x6b7918
constexpr float kCollisionMin = 5.0f;      // 0x6b7840 (0x43fbb0)
constexpr float kBonusTopSpeed = 0.25f;    // 0x6b7920
constexpr float kReverseDelay = 1.0f;      // 0x6b7924
constexpr float kReverseCountdown = 3.0f;  // 0x6b7928
constexpr float kOpponentMin = 0.65f;      // 0x6b7904

float next_random(uint32_t& s) {
    s = s * 1664525u + 1013904223u;
    return float(s >> 8) * (1.0f / 16777216.0f);
}

}  // namespace

StyleItemDesc load_style_item(const ChunkFile& globalb, int row) {
    for (const Chunk& c : globalb.top_level()) {
        if (c.id != kStyleChunk) continue;
        // Lader 0x436000: Zeilen ab 16-Byte-Ausrichtung nach dem Kopf.
        const ByteView rows = c.aligned_payload(globalb.bytes(), 0x10);
        const size_t o = size_t(row) * kStyleRow;
        if (row < 0 || o + kStyleRow > rows.size) break;
        StyleItemDesc d;
        d.continuous = rows.read<uint8_t>(o + 6) != 0;
        d.min_time = rows.read<float>(o + 8);
        d.abort_time = rows.read<float>(o + 0xc);
        d.limit = rows.read<float>(o + 0x10);
        d.cap = rows.read<float>(o + 0x14);
        d.rate = rows.read<float>(o + 0x18);
        return d;
    }
    throw std::runtime_error(globalb.name() + ": Stil-Beschreibung " + std::to_string(row) + " (Chunk 0x34a07) fehlt");
}

// BuildLeaderBoard 0x43de90 und Init 0x43dd40 für das Einzelrennen: der Spieler und 3 Wertungsgegner.
DriftScoring::DriftScoring(const StyleItemDesc& drift, const RacerAiTuning& tuning, int perf_class, float perf_measure,
                           int difficulty, const std::vector<TrackZone>& zones, int direction,
                           std::vector<std::string> names, uint32_t seed, const std::vector<int>& skills,
                           float event_factor)
    : desc_(drift), k_(std::clamp(perf_class, 0, 3)) {
    threshold_ = kStepPoints[k_][0];
    // P = clamp(0.35 g + 0.65, 0.65, 1) mit g = clamp((RideInfo+0x428 - 140) * 10 / 631, 0, 10) (0x57f260);
    // E (Event-Faktor, Ghidra [0x78a380] = EventDesc +0x13c) im Schnellrennen 1.0 (vermutet).
    const float g = std::clamp((perf_measure - 140.0f) * 10.0f / (771.0f - 140.0f), 0.0f, 10.0f);
    opponent_scale_ = std::clamp((1.0f - kOpponentMin) * g + kOpponentMin, kOpponentMin, 1.0f) * event_factor;
    board_.push_back({"Player", 0, true, 0});
    const int d = std::clamp(difficulty, 0, 2);
    for (int j = 0; j < 3; ++j) {
        // Skill -1 im Schnellrennen: Wurf 0x4b4590 gegen die Verteilung der Schwierigkeit (RacerAITuning [482 + 10 d]).
        const float roll = next_random(seed);
        int skill = 9;
        for (int i = 0; i < 10; ++i)
            if (roll <= tuning.v[size_t(482 + 10 * d + i)]) {
                skill = i;
                break;
            }
        // Karriere: Können aus der Gegnerzeile statt des Wurfs.
        if (size_t(j) < skills.size()) skill = std::clamp(skills[size_t(j)], 0, 9);
        Opponent o;
        o.id = 100 + j;
        o.lo = tuning.v[size_t(224 + 21 * skill + 17)];  // Skill-Satz +0x44
        o.hi = tuning.v[size_t(224 + 21 * skill + 18)];  // +0x48
        o.r = next_random(seed);
        opponents_.push_back(o);
        board_.push_back({j < int(names.size()) ? names[size_t(j)] : "Rival " + std::to_string(j + 1), o.id, false, 0});
    }
    for (const TrackZone& z : zones)
        if (z.type == kDriftZone && (z.selector < 0 || z.selector == direction)) zones_.push_back({z, 0});
}

bool DriftScoring::take_reset_request() {
    return std::exchange(reset_request_, false);
}

int DriftScoring::player_place() const {
    for (size_t i = 0; i < board_.size(); ++i)
        if (board_[i].human) return int(i) + 1;
    return 1;
}

void DriftScoring::update(const DriftFrame& f) {
    // MiscStyleManager 0x43fbb0: Stoß ab 5 erfassen.
    if (f.impact >= kCollisionMin) {
        collision_time_ = f.now;
        collision_strength_ = f.impact;
        collision_wall_ = f.wall;
    }
    // DriftManager::Update 0x43e310.
    if (f.finished) {
        update_leaderboard(f);
        // Rennende 0x4337a0: laufende Drift gutschreiben bzw. verfallen lassen.
        if (item_.state == kValid)
            item_.total += item_.current, item_.state = kBanked;
        else if (item_.state == kRunning)
            item_.current = item_.acc = 0, item_.state = kDropped;
        board_[0].points = item_.total;
        return;
    }
    update_reverse(f);
    const float i = intensity(f);
    int m = calc_multiplier(f);
    // CalcBonusZoneMult 0x43e6e0.
    const float b = f.bonus_wheels >= 2 && f.speed > kBonusTopSpeed * f.top_speed ? float(f.bonus_wheels) : 1.0f;
    const float c = collision_intensity(f);
    if (c > kCollisionCancel) {
        m = 1;
        // FinishItem 0x436b40: laufende oder gültige Drift verfällt.
        if (item_.state == kValid || item_.state == kRunning)
            item_.current = item_.acc = 0, item_.state = kDropped, item_.hold = true;
    } else if (i > 0) {
        item_.level = m;
        // Trigger 0x436230: nicht in Zustand 3/4; fortlaufend startet aus "bereit".
        if (item_.state != kBanked && item_.state != kDropped) {
            item_.strength = i * b;
            item_.last = f.now;
            if (item_.state == kReady) item_.state = kRunning, item_.start = f.now;
        }
    }
    update_leaderboard(f);
    mult_ = m;
    update_item(f);
}

// UpdateReverse 0x43ede0: nach 1 s rückwärts oder falsch läuft ein Countdown, nach 4 s Rücksetzen auf die Route.
void DriftScoring::update_reverse(const DriftFrame& f) {
    countdown_ = -1;
    if (f.wrong_way || f.forward_speed < 0) {
        if (reverse_time_ < 0) reverse_time_ = f.now;
        const float t = float(f.now - reverse_time_);
        if (t > kReverseDelay + kReverseCountdown) {
            reverse_time_ = -1;
            reset_request_ = true;
        }
        if (t > kReverseDelay) countdown_ = kReverseDelay + kReverseCountdown - t;
    } else {
        reverse_time_ = -1;
    }
}

// CalcDriftIntensity 0x43e540: nur bei neuem Höchststand des Rennfortschritts.
float DriftScoring::intensity(const DriftFrame& f) {
    float i = 0;
    if (f.progress > max_progress_) {
        const float sa = std::fabs(f.slip);
        const bool counter = std::fabs(f.yaw_rate) > kCounterYaw && f.slip * f.yaw_rate < 0;
        const float vmin = (item_.state != kValid || counter) ? kStartSpeed[k_] : kRunSpeed[k_];
        if (reverse_time_ < 0 && sa > kMinSlip && f.speed > vmin) {
            const float q = f.speed / kIntensitySpeed;
            i = q * q * sa;
        }
    }
    max_progress_ = std::max(max_progress_, f.progress);
    return i;
}

// CalcDriftMultiplier 0x43e790.
int DriftScoring::calc_multiplier(const DriftFrame& f) {
    const int m = mult_;
    int r = m;
    losing_ = too_slow_ = false;
    const float h = kMultSpeed[0];
    if (m >= 2 && (reverse_time_ >= 0 || f.speed < kMultSpeed[m] + h)) {
        losing_ = true;
        if (!(mult_time_ >= 0 && f.now - mult_time_ <= kMultHold)) {
            r = m - 1;
            mult_time_ = f.now;
        }
    } else if (mult_time_ >= 0) {
        too_slow_ = true;
        if (f.now - mult_time_ > kMultHold) mult_time_ = -1;
    } else if (m < 4 && f.speed < kMultSpeed[m + 1] - h) {
        too_slow_ = true;
        mult_time_ = -1;
    } else {
        mult_time_ = -1;
        if (item_.state == kValid && m < 5 && item_.current > float(threshold_)) r = m + 1;
    }
    threshold_ = r < 5 ? kStepPoints[k_][r - 1] : 0;
    return r;
}

// GetCollisionIntensity 0x43e9d0: Stoß 0.5 s lang (Art 3: nur im ersten Bild).
float DriftScoring::collision_intensity(const DriftFrame& f) {
    const double t = collision_time_ < 0 ? 99999.9 : f.now - collision_time_;
    if (t >= kCollisionWindow) {
        collision_lock_ = false;
        return 0;
    }
    if (collision_lock_) return 0;
    collision_lock_ = collision_wall_;
    return collision_strength_;
}

// UpdateLeaderBoard 0x43eb00: Spieler = gutgeschriebene Driftpunkte; die Gegner punkten, wenn der Spieler durch eine
// Zone Typ 6 fährt, einmal je Runde: Zone[Runde 0 ? +0x94 : +0xa4][Klasse] * lerp(lo, hi; r) * E * P.
void DriftScoring::update_leaderboard(const DriftFrame& f) {
    for (DriftScore& s : board_)
        if (s.human) s.points = item_.total;
    const int lap = std::max(f.lap, 0);
    for (Zone& z : zones_) {
        if (!z.zone.contains(f.x, f.y) || z.counter > lap) continue;
        ++z.counter;
        const int base = lap == 0 ? 6 : 10;  // tail[6..9] = +0x94, tail[10..13] = +0xa4
        const float points = float(z.zone.tail[base + k_]);
        for (const Opponent& o : opponents_)
            for (DriftScore& s : board_)
                if (s.id == o.id) s.points += points * (o.lo + (o.hi - o.lo) * o.r) * opponent_scale_;
        break;  // Zone_Find liefert eine Zone
    }
    std::stable_sort(board_.begin(), board_.end(),
                     [](const DriftScore& a, const DriftScore& b) { return a.points > b.points; });
}

// StyleItem 0x436070 mit Rearm 0x436600 (StyleItemTable::Update 0x436940).
void DriftScoring::update_item(const DriftFrame& f) {
    Item& it = item_;
    if (it.hold) {
        it.hold = false;
    } else if (it.state == kBanked || it.state == kDropped) {
        if (it.state == kBanked) best_ = std::max(best_, it.current);
        it.current = it.acc = 0;
        it.start = 0;
        it.state = kReady;
    }
    const double t = f.now - it.last;
    if (t > desc_.abort_time) {
        if (it.state == kValid)
            it.total += it.current, it.state = kBanked;
        else if (it.state == kRunning)
            it.current = it.acc = 0, it.state = kDropped;
    }
    if ((it.state == kValid || it.state == kRunning) && t < 2.0 * f.dt) it.current = item_step(f.dt);
    if (it.state == kRunning && f.now - it.start > desc_.min_time &&
        (desc_.rate > 0 ? it.acc > desc_.limit : it.acc < desc_.limit))
        it.state = kValid;
}

// 0x4361b0: n = Stufe * Rate * Stärke * dt + laufende Punkte, Deckel; Rohsumme ohne Stufe.
float DriftScoring::item_step(float dt) {
    Item& it = item_;
    const float add = desc_.rate * it.strength * dt;
    float n = float(it.level) * add + it.current;
    if (desc_.cap > 0)
        n = std::min(n, desc_.cap);
    else if (desc_.cap < 0)
        n = std::max(n, desc_.cap);
    it.acc += std::min(add, n);
    return n;
}

}  // namespace nfsu
