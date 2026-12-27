#include "netrace/race_referee.h"

#include <algorithm>
#include <tuple>

namespace nfsu::netrace {
namespace {

bool same(const PlayerResult& a, const PlayerResult& b) {
    const auto fields = [](const PlayerResult& r) {
        return std::tie(r.ending, r.place, r.time, r.best_lap, r.points, r.top_speed, r.shifts, r.perfect_shifts);
    };
    return fields(a) == fields(b);
}

bool same(const RaceTable& a, const RaceTable& b) {
    if (a.complete != b.complete) return false;
    for (size_t i = 0; i < a.players.size(); ++i) {
        const std::optional<PlayerResult>&left = a.players[i], &right = b.players[i];
        if (left.has_value() != right.has_value()) return false;
        if (left && right && !same(*left, *right)) return false;
    }
    return true;
}

}  // namespace

RaceReferee::RaceReferee(const RaceRules& rules, const std::vector<uint8_t>& players) : rules_(rules) {
    for (const uint8_t player : players) {
        Driver d;
        d.player = player;
        drivers_.push_back(d);
    }
    give_places();
}

RaceReferee::Driver* RaceReferee::find(uint8_t player) {
    const auto it =
        std::find_if(drivers_.begin(), drivers_.end(), [player](const Driver& d) { return d.player == player; });
    return it == drivers_.end() ? nullptr : &*it;
}

void RaceReferee::lap(uint8_t player, const LapReport& report) {
    Driver* d = find(player);
    if (!d || report.lap != d->laps.size() + 1 || static_cast<int>(report.lap) > rules_.laps) return;
    if (!d->laps.empty() && report.time < d->laps.back()) return;
    d->laps.push_back(report.time);
    judge();
}

void RaceReferee::seen(uint8_t player, uint32_t race_time, int laps) {
    Driver* d = find(player);
    if (!d || race_time < d->seen_at) return;
    d->seen_at = race_time;
    d->seen_laps = laps;
    if (rules_.knockout) judge();
}

void RaceReferee::finish(uint8_t player, const PlayerResult& result) {
    Driver* d = find(player);
    if (!d || d->result.ending != Ending::Running) return;
    const bool home = result.ending == Ending::Finished;
    if (!home && result.ending != Ending::BlownEngine && result.ending != Ending::Totaled) return;
    if (home && (static_cast<int>(d->laps.size()) < rules_.laps || result.time < d->laps.back())) return;
    d->result = result;
    judge();
}

void RaceReferee::left(uint8_t player, uint32_t race_time) {
    Driver* d = find(player);
    if (!d || d->result.ending != Ending::Running) return;
    d->result.ending = Ending::Disconnected;
    d->result.time = race_time;
    judge();
}

void RaceReferee::adopt(uint8_t player, const PlayerResult& result) {
    Driver* d = find(player);
    if (!d) return;
    d->result = result;
    judge();
}

bool RaceReferee::take_change() {
    const bool changed = changed_;
    changed_ = false;
    return changed;
}

void RaceReferee::judge() {
    if (rules_.knockout)
        for (size_t lap = 1; lap < drivers_.size(); ++lap) knock_out(lap);
    give_places();
}

// As Race::knock_out (0x4356dc): of n cars n - lap go on after a lap, whoever is behind them is out. Somebody whose
// report has not come yet is out as soon as his car was seen later than that without the lap.
void RaceReferee::knock_out(size_t lap) {
    std::vector<std::pair<uint32_t, uint8_t>> done;
    for (const Driver& d : drivers_)
        if (d.laps.size() >= lap) done.emplace_back(d.laps[lap - 1], d.player);
    const size_t survivors = drivers_.size() - lap;
    if (done.size() < survivors) return;
    std::sort(done.begin(), done.end());
    const auto last = done[survivors - 1];
    for (Driver& d : drivers_) {
        const bool racing = d.result.ending == Ending::Running || d.result.ending == Ending::Finished;
        if (!racing) continue;
        const bool too_late = d.laps.size() >= lap ? std::make_pair(d.laps[lap - 1], d.player) > last
                                                   : d.seen_at > last.first && d.seen_laps < static_cast<int>(lap);
        if (!too_late) continue;
        d.result.ending = Ending::KnockedOut;
        d.result.time = last.first;
    }
}

// Those at the finish from the front by time or points, those who are out from the back, the first one last (0x43577c).
void RaceReferee::give_places() {
    std::vector<Driver*> home, out;
    bool complete = true;
    for (Driver& d : drivers_) {
        d.result.place = 0;
        if (d.result.ending == Ending::Running) {
            complete = false;
        } else {
            (d.result.ending == Ending::Finished ? home : out).push_back(&d);
        }
    }
    const bool by_points = rules_.by_points;
    std::sort(home.begin(), home.end(), [by_points](const Driver* a, const Driver* b) {
        if (by_points && a->result.points != b->result.points) return a->result.points > b->result.points;
        return std::tie(a->result.time, a->player) < std::tie(b->result.time, b->player);
    });
    std::sort(out.begin(), out.end(), [](const Driver* a, const Driver* b) {
        return std::tie(a->result.time, b->player) < std::tie(b->result.time, a->player);
    });
    for (size_t i = 0; i < home.size(); ++i) home[i]->result.place = static_cast<uint8_t>(i + 1);
    for (size_t i = 0; i < out.size(); ++i) out[i]->result.place = static_cast<uint8_t>(drivers_.size() - i);

    RaceTable table;
    table.complete = complete;
    for (const Driver& d : drivers_) table.players.at(d.player) = d.result;
    if (!same(table, table_)) changed_ = true;
    table_ = table;
}

}  // namespace nfsu::netrace
