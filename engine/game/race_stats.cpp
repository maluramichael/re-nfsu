#include "game/race_stats.h"

#include <istream>
#include <ostream>

#include "game/race_simulation.h"

namespace nfsu {

namespace {
StatsKind stats_kind(StyleMode mode) {
    switch (mode) {
        case StyleMode::Sprint:
            return StatsKind::Sprint;
        case StyleMode::Drag:
            return StatsKind::Drag;
        case StyleMode::Drift:
            return StatsKind::Drift;
        default:
            return StatsKind::Circuit;
    }
}

}  // namespace

void RaceStats::record(StatsKind k, Outcome outcome, int style_points) {
    KindStats& s = kind[size_t(k)];
    ++s.starts;
    if (outcome == Outcome::Won) ++s.wins;
    s.style += style_points < 0 ? 0 : style_points;
}

void RaceStats::record_race(const RaceSimulation& sim, int style_points) {
    const StatsKind k = stats_kind(sim.style_mode());
    const RacerStatus& me = sim.race().racer(0);
    bool won = me.finished && !me.knocked_out && !me.retired && me.position == 1;
    if (const DriftScoring* d = sim.drift()) {
        const auto& board = d->leaderboard();
        won = !board.empty() && board.front().human;
    }
    record(k, won ? Outcome::Won : Outcome::Lost, style_points);
    if (me.retired == kDragTotaled) ++totaled;
    meters += sim.player_meters();
}

void RaceStats::add(const RaceStats& o) {
    for (size_t i = 0; i < kind.size(); ++i) {
        kind[i].starts += o.kind[i].starts;
        kind[i].wins += o.kind[i].wins;
        kind[i].style += o.kind[i].style;
    }
    totaled += o.totaled;
    meters += o.meters;
}

int RaceStats::starts() const {
    int n = 0;
    for (const KindStats& s : kind) n += s.starts;
    return n;
}

int RaceStats::wins() const {
    int n = 0;
    for (const KindStats& s : kind) n += s.wins;
    return n;
}

int RaceStats::win_percent() const {
    const int n = starts();
    return n > 0 ? int(float(wins()) / float(n) * 100.0f) : 0;
}

void RaceStats::write(std::ostream& out) const {
    out << "stats";
    for (const KindStats& s : kind) out << ' ' << s.starts << ' ' << s.wins << ' ' << s.style;
    out << ' ' << totaled << ' ' << int(meters) << "\n";
}

void RaceStats::read(std::istream& in) {
    RaceStats r;
    int m = 0;
    for (KindStats& s : r.kind) in >> s.starts >> s.wins >> s.style;
    in >> r.totaled >> m;
    r.meters = float(m);
    if (in) *this = r;
}

}  // namespace nfsu
