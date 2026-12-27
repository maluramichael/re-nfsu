#include "game/lap_time_table.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

constexpr double kDefaultRate = 1.0 / 180.0;  // 0x6ccd40, until the first slot with a speed

// Part of the lap since the finish line, [0, 1) (0x434a10).
double lap_part(double percent, double finish_percent) {
    double p = (percent - finish_percent) * 0.01;
    if (p < 0) p += 1;
    return p;
}

// Point of the racing line next to the node.
Vec3 line_point(const RoadNode& n, size_t slot) {
    const float o = n.line_offset[slot];
    return {n.position.x + n.forward.y * o, n.position.y - n.forward.x * o, 0.0f};
}

// Laps per second between two points at from and to (parts of the lap), 0 without a speed or a distance.
double lap_rate(double from, double to, double metres, double speed) {
    if (speed <= 0 || metres <= 0) return 0;
    double way = to - from;
    // One of them is behind the finish line, the other before it.
    if (way > 0.5)
        way -= 1;
    else if (way < -0.5)
        way += 1;
    return way / (metres / speed);
}

}  // namespace

LapTimeTable::LapTimeTable() {
    add_up();
}

LapTimeTable::LapTimeTable(const RoadNetwork& roads, const Race& race, int line) {
    const Route& route = race.route();
    const double finish = race.boundaries()[size_t(race.finish_index())];
    const bool reverse = route.reverse();
    const size_t slot = size_t(std::clamp(line, 0, kRacingLines - 1) + (reverse ? kRacingLines : 0));
    for (const RoadSection& s : roads.sections) {
        if (!s.racing_line[slot]) continue;
        const size_t n = s.nodes.size();
        for (size_t i = 0; i + 1 < n; ++i) {
            const RoadNode& a = s.nodes[reverse ? n - 1 - i : i];
            const Vec3 p = line_point(a, slot), q = line_point(s.nodes[reverse ? n - 2 - i : i + 1], slot);
            const double from = lap_part(double(route.project(p).fraction) * 100.0, finish);
            const double to = lap_part(double(route.project(q).fraction) * 100.0, finish);
            const double dx = double(q.x) - p.x, dy = double(q.y) - p.y;
            const double metres = std::sqrt(dx * dx + dy * dy);
            const double rate = lap_rate(from, to, metres, a.line_speed[slot]);
            Slot& out = slots_[size_t(from * kSlots) % kSlots];
            if (rate > 0 && out.rate == 0) out.rate = rate;
        }
    }
    add_up();
}

void LapTimeTable::add_up() {
    double rate = kDefaultRate, t = 0;
    for (Slot& s : slots_) {
        if (s.rate == 0) s.rate = rate;  // no node in this part of the lap: as before it
        rate = s.rate;
        s.start = t;
        t += 1.0 / kSlots / rate;
    }
    lap_seconds_ = t;
}

double LapTimeTable::seconds(float progress) const {
    const double p = std::max(0.0, double(progress));
    const double laps = std::floor(p), part = p - laps;
    const size_t i = std::min(size_t(part * kSlots), size_t(kSlots - 1));
    return laps * lap_seconds_ + slots_[i].start + (part - double(i) / kSlots) / slots_[i].rate;
}

double time_gap(const LapTimeTable& table, const RacerStatus& racer, const RacerStatus& other, double race_time) {
    const bool racer_done = racer.finished && !racer.knocked_out && !racer.retired;
    const bool other_done = other.finished && !other.knocked_out && !other.retired;
    if (racer_done && other_done) return racer.finish_time - other.finish_time;
    // One is in the finish: its time against the time the other one will need.
    if (other_done)
        return table.seconds(float(other.max_lap)) - table.seconds(racer.progress) + race_time - other.finish_time;
    if (racer_done)
        return table.seconds(other.progress) - table.seconds(float(racer.max_lap)) + racer.finish_time - race_time;
    return table.seconds(other.progress) - table.seconds(racer.progress);
}

}  // namespace nfsu
