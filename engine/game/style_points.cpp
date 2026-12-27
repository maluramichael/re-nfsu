#include "game/style_points.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

#include "assets/chunk.h"
#include "game/career.h"

namespace nfsu {
namespace {

constexpr uint32_t kStyleChunk = 0x34a07;
constexpr size_t kStyleRow = 0x20;
constexpr float kDegrees = 57.29578f;

// Kollision (0x43fbb0)
constexpr float kHitMin = 5.0f;     // 0x6b7840
constexpr float kHitClean = 10.0f;  // 0x6b7830: ab hier sind die "sauber"-Merker weg
constexpr float kHitFull = 40.0f;   // 0x6b783c: Verkehrstreffer mit Stärke 1
constexpr float kHitSettle = 0.5f;  // 0x6b7838 / 0x6b7868: Ruhe nach einem Stoß
// Sprung (0x43f550)
constexpr float kAirUpright = 0.8f;  // 0x6cc95c
constexpr float kAirHeight = 0.75f;  // 0x6b7850
// Powerslide (0x43f8b0)
constexpr float kSlideAngle = 5.0f / kDegrees;  // 0x6b7844
constexpr float kSlideSpeed = 25.0f;            // 0x6b7848
constexpr float kSlideScale = 20.0f;            // 0x6b784c
// 360 (0x43f9b0)
constexpr float kSpinStart = 2.0f;   // 0x6b7854, rad/s
constexpr float kSpinHold = 1.0f;    // 0x6b7858
constexpr float kSpinHalf = 170.0f;  // 0x6cccac, Grad
// Knapp vorbei (0x43f630)
constexpr float kMissSpeed = 20.116228f;    // 0x6b7864, eigenes Tempo
constexpr float kMissClosing = 40.232456f;  // 0x6b7860, Tempo zueinander
constexpr float kMissGap = 1.5f;            // 0x6b785c
constexpr float kMissLeave = 1.5f * 1.25f;  // mal 0x6ccc5c
constexpr float kMissDeck = 3.0f;           // eigene Grenze: darüber oder darunter ist es eine andere Fahrbahn
// Vorsprung am Start und Windschatten (0x43fa90, 0x426300)
constexpr float kStartFrom = 1.0f, kStartTo = 1.5f;  // 0x6b786c, 0x6b7870
constexpr float kDraftSpeed = 20.0f;                 // 0x6b7874
constexpr float kDraftMin = 0.25f;                   // 0x6b7878
constexpr float kDraftRange = 60.0f;                 // 0x70629c
constexpr float kDraftCone = 0.95f;                  // 0x6b7b50
constexpr float kDraftCap = 0.9f;                    // 0x6b7b54
// Drift (0x43ef30, 0x43e455)
constexpr float kChainPeak = 0.4f;         // 0x6b7930
constexpr float kChainBack = 0.4f / 1.5f;  // durch 0x6ccc0c
constexpr float kChainSpeed = 17.88109f;   // 0x6b792c
constexpr int kMilestones = 7;             // Posten 4..10 (0x6b78e0)

// Reichweite des Windschattens in m über dem Tempo des Vordermanns (Kurve 0x706280).
float draft_reach(float speed) {
    if (speed <= 1.0f) return 0;
    if (speed <= 5.0f) return (speed - 1.0f) * 2.5f;
    return 10.0f + (std::min(speed, 150.0f) - 5.0f) * 50.0f / 145.0f;
}

// Abfall des Windschattens über Abstand / Reichweite (0x700d3c).
float draft_falloff(float x) {
    constexpr float kSteps[6] = {1.0f, 0.9f, 0.75f, 0.55f, 0.3f, 0.0f};
    const float at = std::clamp(x, 0.0f, 1.0f) * 5.0f;
    const int i = std::min(int(at), 4);
    return kSteps[i] + (kSteps[i + 1] - kSteps[i]) * (at - float(i));
}

struct Point {
    float x = 0, y = 0;
};

// Ecken der Grundfläche, im Umlauf.
void corners(const StyleCar& c, Point out[4]) {
    float fx = c.forward.x, fy = c.forward.y;
    const float n = std::sqrt(fx * fx + fy * fy);
    fx = n > 1e-5f ? fx / n : 1.0f;
    fy = n > 1e-5f ? fy / n : 0.0f;
    const float lx = fx * c.half_length, ly = fy * c.half_length;
    const float sx = -fy * c.half_width, sy = fx * c.half_width;
    out[0] = {c.position.x + lx + sx, c.position.y + ly + sy};
    out[1] = {c.position.x - lx + sx, c.position.y - ly + sy};
    out[2] = {c.position.x - lx - sx, c.position.y - ly - sy};
    out[3] = {c.position.x + lx - sx, c.position.y + ly - sy};
}

float point_segment(Point p, Point a, Point b) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float len = dx * dx + dy * dy;
    const float t = len > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len, 0.0f, 1.0f) : 0.0f;
    const float x = a.x + dx * t - p.x, y = a.y + dy * t - p.y;
    return std::sqrt(x * x + y * y);
}

// Trennachse entlang der Kanten von a.
bool separated(const Point a[4], const Point b[4]) {
    for (int e = 0; e < 4; ++e) {
        const float nx = a[(e + 1) % 4].y - a[e].y, ny = a[e].x - a[(e + 1) % 4].x;
        float lo_a = 1e30f, hi_a = -1e30f, lo_b = 1e30f, hi_b = -1e30f;
        for (int i = 0; i < 4; ++i) {
            const float pa = a[i].x * nx + a[i].y * ny, pb = b[i].x * nx + b[i].y * ny;
            lo_a = std::min(lo_a, pa);
            hi_a = std::max(hi_a, pa);
            lo_b = std::min(lo_b, pb);
            hi_b = std::max(hi_b, pb);
        }
        if (hi_a < lo_b || hi_b < lo_a) return true;
    }
    return false;
}

float angle_between(float a, float b) {
    float d = std::fmod(std::fabs(a - b), 360.0f);
    return std::min(d, 360.0f - d);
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
        d.name = rows.read<uint32_t>(o);
        d.continuous = rows.read<uint8_t>(o + 6) != 0;
        d.modes = rows.read<uint8_t>(o + 7);
        d.min_time = rows.read<float>(o + 8);
        d.abort_time = rows.read<float>(o + 0xc);
        d.limit = rows.read<float>(o + 0x10);
        d.cap = rows.read<float>(o + 0x14);
        d.rate = rows.read<float>(o + 0x18);
        // Bytes mit Vorzeichen (Höchstzahl -1 = unbegrenzt).
        const auto signed_byte = [&](size_t at) {
            const int b = rows.read<uint8_t>(o + at);
            return b < 128 ? b : b - 256;
        };
        d.max_level = signed_byte(0x1c);
        d.level_step = signed_byte(0x1d);
        d.max_count = signed_byte(0x1e);
        return d;
    }
    throw std::runtime_error(globalb.name() + ": Stil-Beschreibung " + std::to_string(row) + " (Chunk 0x34a07) fehlt");
}

std::vector<StyleItemDesc> load_style_items(const ChunkFile& globalb) {
    std::vector<StyleItemDesc> out;
    out.reserve(kStyleItems);
    for (int row = 0; row < kStyleItems; ++row) out.push_back(load_style_item(globalb, row));
    return out;
}

float style_draft(Vec3 self, const StyleCar& other) {
    const Vec3 v = other.velocity;
    const float speed = std::sqrt(dot(v, v));
    if (speed < 1.0f) return 0;
    const Vec3 d = other.position - self;
    const float dist = std::sqrt(dot(d, d));
    if (dist < 1e-5f || dist > kDraftRange) return 0;
    // Der andere liegt voraus in seiner eigenen Fahrtrichtung.
    const float cone = (dot(d, v) / (dist * speed) - kDraftCone) / (1.0f - kDraftCone);
    if (cone <= 0) return 0;
    const float reach = draft_reach(speed) * cone;
    if (reach < 1e-5f) return 0;
    return draft_falloff(dist / reach);
}

float style_gap(const StyleCar& a, const StyleCar& b) {
    Point pa[4], pb[4];
    corners(a, pa);
    corners(b, pb);
    if (!separated(pa, pb) && !separated(pb, pa)) return 0;
    float best = 1e30f;
    for (int i = 0; i < 4; ++i)
        for (int e = 0; e < 4; ++e) {
            best = std::min(best, point_segment(pa[i], pb[e], pb[(e + 1) % 4]));
            best = std::min(best, point_segment(pb[i], pa[e], pa[(e + 1) % 4]));
        }
    return best;
}

StylePoints::StylePoints(std::vector<StyleItemDesc> items, StyleMode mode)
    : desc_(std::move(items)), mode_(uint8_t(mode)) {
    desc_.resize(kStyleItems);
    items_.resize(kStyleItems);
}

bool StylePoints::enabled(int item) const {
    return (desc_[size_t(item)].modes & mode_) != 0;
}

int StylePoints::points(int item) const {
    return int(items_.at(size_t(item)).total);
}

// StyleItem::Trigger 0x436230.
void StylePoints::trigger(int item, float strength) {
    if (!enabled(item)) return;
    const StyleItemDesc& d = desc_[size_t(item)];
    Item& it = items_[size_t(item)];
    if (d.max_count >= 0 && it.count >= d.max_count) return;
    if (it.state == kBanked || it.state == kDropped) return;
    it.strength = strength;
    it.last = now_;
    if (d.continuous) {
        if (it.state == kReady) {
            it.state = kRunning;
            it.start = now_;
        }
        return;
    }
    const float before = it.current;
    const float n = step(item, 1.0f);
    if (d.rate < 0 ? n < d.limit : n > d.limit) {
        it.current = n;
        it.start = now_;
        bank(it);
    } else {
        it.current = before;
    }
}

// 0x4361b0: n = Stufe * Rate * Stärke * dt + laufende Punkte, Deckel; Rohsumme ohne Stufe.
float StylePoints::step(int item, float dt) {
    const StyleItemDesc& d = desc_[size_t(item)];
    Item& it = items_[size_t(item)];
    const float add = d.rate * it.strength * dt;
    float n = float(it.level) * add + it.current;
    if (d.cap > 0)
        n = std::min(n, d.cap);
    else if (d.cap < 0)
        n = std::max(n, d.cap);
    it.acc += std::min(add, n);
    return n;
}

void StylePoints::bank(Item& it) {  // 0x4364d0
    it.total += it.current;
    it.state = kBanked;
}

void StylePoints::drop(Item& it) {  // 0x436460
    it.current = it.acc = 0;
    it.state = kDropped;
}

void StylePoints::rearm(int item) {  // 0x436600, 0x4366c0
    const StyleItemDesc& d = desc_[size_t(item)];
    Item& it = items_[size_t(item)];
    if (it.state == kBanked) {
        ++it.count;
        if (it.level < d.max_level) it.level += d.level_step;
    }
    it.current = it.acc = 0;
    it.start = 0;
    it.state = kReady;
}

void StylePoints::car_reset() {
    Item& air = items_[style_item::kHangTime];
    if (air.state == kRunning || air.state == kValid) {
        drop(air);
        air.last = -1e9;
    }
    spin_stage_ = 0;
    miss_car_ = -1;
}

void StylePoints::reset_level(int item) {  // 0x436780
    items_[size_t(item)].level = 1;
}

void StylePoints::note(int item) {
    const Item& it = items_[size_t(item)];
    if (it.state != kValid && it.state != kBanked && it.state != kDropped) return;
    StyleNotice n;
    n.item = item;
    n.name = desc_[size_t(item)].name;
    n.points = it.current;
    n.level = it.level;
    n.continuous = desc_[size_t(item)].continuous;
    n.dropped = it.state == kDropped;
    n.banked = it.state == kBanked;
    for (StyleNotice& old : notices_)
        if (old.item == item) {
            old = n;
            return;
        }
    notices_.push_back(n);
}

// StyleItemTable::Update 0x436940 mit StyleItem::Update 0x436070.
void StylePoints::tick(float dt) {
    for (int i = 0; i < kStyleItems; ++i) {
        if (!enabled(i)) continue;
        note(i);
        const StyleItemDesc& d = desc_[size_t(i)];
        Item& it = items_[size_t(i)];
        if (it.state == kBanked || it.state == kDropped) rearm(i);
        const double since = now_ - it.last;
        if (since > d.abort_time) {
            if (it.state == kValid) {
                bank(it);
            } else if (it.state == kRunning) {
                drop(it);
                rearm(i);
            }
        }
        if ((it.state == kValid || it.state == kRunning) && since < 2.0 * dt) it.current = step(i, dt);
        if (it.state == kRunning && now_ - it.start > d.min_time &&
            (d.rate > 0 ? it.acc > d.limit : it.acc < d.limit)) {
            ++it.count;
            it.state = kValid;
        }
    }
    recount();
}

void StylePoints::recount() {  // 0x436ba0
    total_ = 0;
    for (int i = 0; i < kStyleItems; ++i)
        if (i != style_item::kDrift && enabled(i)) total_ += int(items_[size_t(i)].total);
}

std::vector<StyleNotice> StylePoints::take_notices() {
    std::vector<StyleNotice> out;
    out.swap(notices_);
    return out;
}

std::vector<StyleLine> StylePoints::lines() const {
    std::vector<StyleLine> out;
    for (int i = 0; i < kStyleItems; ++i)
        if (i != style_item::kDrift && enabled(i) && points(i) != 0)
            out.push_back({i, desc_[size_t(i)].name, points(i)});
    return out;
}

// MiscStyleManager::OnCollision 0x43fbb0.
void StylePoints::collisions(const StyleFrame& f) {
    if (f.impact < kHitMin) return;
    if (f.impact > kHitClean) clean_section_ = clean_lap_ = clean_race_ = false;
    if (f.car_impact >= kHitMin) {
        if (f.traffic_impact >= kHitMin) trigger(style_item::kHitTraffic, std::min(f.traffic_impact / kHitFull, 1.0f));
        reset_level(style_item::kNearMiss);
    }
    collision_time_ = now_;
}

// 0x43f430: Abschnitt und Runde abgeschlossen.
void StylePoints::sections(int checkpoint, int lap, bool leading) {
    if (checkpoint > checkpoint_) {
        checkpoint_ = checkpoint;
        if (!clean_section_) {
            clean_section_ = true;
            reset_level(style_item::kCleanSection);
        } else {
            trigger(style_item::kCleanSection, 1.0f);
        }
    }
    if (lap > lap_) {
        lap_ = lap;
        if (!clean_lap_) {
            clean_lap_ = true;
            reset_level(style_item::kCleanLap);
        } else {
            trigger(style_item::kCleanLap, 1.0f);
        }
        if (leading)
            trigger(style_item::kLeadLap, 1.0f);
        else
            reset_level(style_item::kLeadLap);
    }
}

void StylePoints::air_and_slide(const StyleFrame& f) {
    // Sprung 0x43f550: alle Räder in der Luft; solange er noch nicht zählt, auch aufrecht und ohne frischen Stoß.
    const bool counting = items_[style_item::kHangTime].state == kValid;
    if (f.wheels_on_ground == 0 && (counting || (f.up_z > kAirUpright && now_ - collision_time_ > kHitSettle)) &&
        f.height > kAirHeight)
        trigger(style_item::kHangTime, 1.0f);
    // Powerslide 0x43f8b0.
    const float slip = f.forward_speed >= 1.0f ? std::fabs(f.slip) : 0.0f;
    if (slip > kSlideAngle && f.speed > kSlideSpeed && f.wheels_on_ground == 4)
        trigger(style_item::kPowerslide, std::min(f.speed * slip / kSlideScale, 1.0f));
}

// 0x43f9b0: zwei halbe Drehungen nacheinander, solange sich das Auto schnell genug dreht.
void StylePoints::spin(const StyleFrame& f) {
    const float heading = f.heading * kDegrees;
    if (f.wheels_on_ground != 4 || std::fabs(f.yaw_rate) <= (spin_stage_ == 0 ? kSpinStart : kSpinHold)) {
        spin_stage_ = 0;
        return;
    }
    if (spin_stage_ == 0) {
        spin_from_ = heading;
        spin_stage_ = 1;
    } else if (angle_between(heading, spin_from_) >= kSpinHalf) {
        ++spin_stage_;
        spin_from_ = heading;
    }
    if (spin_stage_ == 3) {
        trigger(style_item::kFullSpin, 1.0f);
        spin_stage_ = 0;
    }
}

// 0x43f630: ein Auto kommt sehr nah und sehr schnell heran und entfernt sich ohne Berührung wieder.
void StylePoints::near_miss(const StyleFrame& f) {
    // Ein berührtes Auto zählt erst wieder, wenn es weg war (das Paar behält im Original den Kontakt, +0x264).
    auto gap_to = [&](int id) {
        for (const StyleCar& o : f.others)
            if (o.id == id) return style_gap(f.car, o);
        return kMissLeave + 1.0f;  // verschwunden zählt wie vorbei
    };
    if (touched_car_ >= 0 && gap_to(touched_car_) > kMissLeave) touched_car_ = -1;
    if (f.speed <= kMissSpeed || now_ - collision_time_ <= kHitSettle) {
        miss_car_ = -1;
        return;
    }
    if (miss_car_ < 0) {
        for (const StyleCar& o : f.others) {
            const Vec3 closing = o.velocity - f.car.velocity;
            if (o.id == touched_car_ || std::fabs(o.position.z - f.car.position.z) > kMissDeck ||
                dot(closing, closing) <= kMissClosing * kMissClosing)
                continue;
            const float gap = style_gap(f.car, o);
            if (gap > 0 && gap < kMissGap) {
                miss_car_ = o.id;
                break;
            }
        }
        return;
    }
    const float gap = gap_to(miss_car_);
    if (gap <= 0) {
        touched_car_ = miss_car_;
        miss_car_ = -1;
    } else if (gap > kMissLeave) {
        trigger(style_item::kNearMiss, 1.0f);
        miss_car_ = -1;
    }
}

// UpdateSpeedGate 0x43ef30, Wandposten und Pendeln aus DriftManager::Update 0x43e310.
void StylePoints::drift_extras(const StyleFrame& f) {
    const StyleFrame::Drift& d = f.drift;
    if (!d.valid) {
        slip_peak_ = 0;
        milestone_ = 0;
        reset_level(style_item::kChainedDrift);
    } else {
        if (d.bonus > 1) trigger(style_item::kBonusZone, float(d.bonus) / 2.0f);
        const int next = style_item::kFirstMilestone + milestone_;
        if (milestone_ < kMilestones && d.current > desc_[size_t(next)].min_time) {
            trigger(next, 1.0f);
            milestone_text_ = desc_[size_t(next)].name;
            ++milestone_;
        }
        if (slip_peak_ == 0 || (f.slip * slip_peak_ > 0 && std::fabs(f.slip) > std::fabs(slip_peak_)))
            slip_peak_ = f.slip;
    }
    if (d.hit > kHitMin) {
        clean_section_ = clean_lap_ = clean_race_ = false;
        if (d.wall) trigger(style_item::kWallImpact, d.hit);
    }
    if (d.valid && d.gaining && f.slip * slip_peak_ < 0 && std::fabs(f.slip) > kChainBack) {
        if (std::fabs(slip_peak_) > kChainPeak && f.speed > kChainSpeed) trigger(style_item::kChainedDrift, 1.0f);
        slip_peak_ = f.slip;
    }
}

// Reihenfolge wie 0x430b29..0x430b82: Auslöser (0x43f240), Drift (0x43e310), Posten (0x436940).
void StylePoints::update(const StyleFrame& f) {
    if (finished_) return;
    now_ = f.now;
    if (f.running) {
        collisions(f);
        sections(f.checkpoint, f.lap, f.position == 1);
        air_and_slide(f);
        spin(f);
        near_miss(f);
        if (f.racers > 1 && f.race_time > kStartFrom && f.race_time < kStartTo && f.position == 1)
            trigger(style_item::kHeadStart, 1.0f);
        float draft = 0;
        for (const StyleCar& o : f.others) draft += style_draft(f.car.position, o);
        draft = std::min(draft, kDraftCap);
        if (f.speed > kDraftSpeed && draft > kDraftMin) trigger(style_item::kDrafting, draft);
        if (f.shortcut >= 0 && std::find(shortcuts_.begin(), shortcuts_.end(), f.shortcut) == shortcuts_.end()) {
            shortcuts_.push_back(f.shortcut);
            trigger(style_item::kShortcut, 1.0f);
        }
        if (mode_ == uint8_t(StyleMode::Drift)) drift_extras(f);
    } else if (f.purge) {
        trigger(style_item::kNosPurge, 1.0f);
    }
    tick(f.dt);
}

// Spieler im Ziel (0x43f240, Zweig Player+0x58) und Rennende 0x4337a0.
void StylePoints::finish(const StyleFinish& f) {
    if (finished_) return;
    finished_ = true;
    sections(f.checkpoint, f.lap, f.place == 1);
    const bool drift = mode_ == uint8_t(StyleMode::Drift);
    if (!f.retired && clean_race_ && f.lap >= f.lap_target) trigger(style_item::kCleanRace, 1.0f);
    if (f.racers > 1 || drift) {
        if (!f.retired && f.place == 1) trigger(style_item::kVictory, 1.0f);
    } else if (!f.retired && f.time_limit > 0 && f.finish_time > 0 && f.finish_time < f.time_limit) {
        trigger(style_item::kTimeBonus, float(f.time_limit - f.finish_time));
    }
    recount();
    // Motor- und Totalschaden im Drag nehmen alles wieder weg (Rate -1, Stärke = Summe).
    if (total_ > 0 && f.retired == 7) trigger(style_item::kTotaled, float(total_));
    if (total_ > 0 && f.retired == 6) trigger(style_item::kBlownEngine, float(total_));
    // FinishAll 0x436b70: gültige Posten gutschreiben, die übrigen verfallen.
    for (int i = 0; i < kStyleItems; ++i) {
        Item& it = items_[size_t(i)];
        if (!enabled(i)) continue;
        if (it.state == kValid)
            bank(it);
        else if (it.state == kRunning)
            drop(it);
        note(i);
        if (it.state != kReady) rearm(i);
    }
    recount();
}

int style_award(int total, float reputation) {
    const int points = int(std::floor(std::max(reputation, 1.0f))) * total;
    return std::max(points, 0);
}

std::vector<StyleReward> book_style_points(Career& career, const std::vector<StyleReward>& rewards, int points) {
    std::vector<StyleReward> unlocked;
    if (points <= 0) return unlocked;
    const int before = career.style_points();
    career.add_style_points(points);
    for (const StyleReward& r : rewards)
        if (r.threshold > before && r.threshold <= career.style_points()) unlocked.push_back(r);
    return unlocked;
}

}  // namespace nfsu
