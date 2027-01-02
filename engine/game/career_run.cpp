#include "game/career_run.h"

#include <algorithm>
#include <numeric>
#include <stdexcept>

#include "game/career.h"

namespace nfsu {

int tournament_points(int place) {
    static const int kPoints[] = {8, 6, 4, 2};  // 0x6ee3c8..0x6ee3d4
    if (place < 1) place = 1;
    return place <= 4 ? kPoints[place - 1] : 0;
}

CareerRun::CareerRun(CareerEvent event, int difficulty, std::vector<CareerEntrant> entrants)
    : event_(std::move(event)), difficulty_(std::clamp(difficulty, 0, 2)), entrants_(std::move(entrants)) {
    if (event_.stages.empty()) throw std::runtime_error("Karriere-Event " + std::to_string(event_.id) + " ohne Etappe");
    results_.resize(event_.stages.size());
}

const CareerEntrant* CareerRun::entrant(int id) const {
    for (const CareerEntrant& e : entrants_)
        if (e.id == id) return &e;
    return nullptr;
}

void CareerRun::record_stage(std::vector<StageRow> rows) {
    results_[size_t(stage_)] = std::move(rows);
}

const StageRow* CareerRun::row(int stage, int id) const {
    for (const StageRow& r : results_.at(size_t(stage)))
        if (r.id == id) return &r;
    return nullptr;
}

bool CareerRun::has_next_stage() const {
    if (stage_ + 1 >= stage_count()) return false;
    const StageRow* me = row(stage_, 0);
    return me && me->finished;
}

bool CareerRun::advance() {
    if (!has_next_stage()) return false;
    ++stage_;
    return true;
}

void CareerRun::restart_stage() {
    won_ = player_won();
    results_[size_t(stage_)].clear();
}

void CareerRun::restart_event() {
    won_ = player_won();
    for (std::vector<StageRow>& r : results_) r.clear();
    stage_ = 0;
}

int CareerRun::stage_points(int id) const {
    const StageRow* r = row(stage_, id);
    return r ? tournament_points(r->place) : 0;
}

int CareerRun::total_points(int id) const {
    int sum = 0;
    for (int s = 0; s < stage_count(); ++s)
        if (const StageRow* r = row(s, id)) sum += tournament_points(r->place);
    return sum;
}

std::vector<size_t> CareerRun::standings() const {
    std::vector<size_t> order(entrants_.size());
    std::iota(order.begin(), order.end(), size_t(0));
    std::stable_sort(order.begin(), order.end(),
                     [&](size_t a, size_t b) { return total_points(entrants_[a].id) > total_points(entrants_[b].id); });
    return order;
}

bool CareerRun::player_won() const {
    if (won_) return true;
    for (int s = 0; s < stage_count(); ++s) {
        const StageRow* me = row(s, 0);
        if (!me || !me->finished) return false;
    }
    if (is_tournament()) return !entrants_.empty() && entrants_[standings().front()].id == 0;
    if (event_.mode == 4) {
        // +0x1c in Sekunden: StartRaceFromEvent 0x4b5fe9 rechnet es mit 4000 (0x6cc9fc) in Ticks um.
        const double t = row(stage_, 0)->time;
        return t > 0 && t < event_.time_limit[difficulty_];
    }
    for (int s = 0; s < stage_count(); ++s)
        if (row(s, 0)->place != 1) return false;
    return true;
}

std::vector<PostRaceButton> post_race_buttons(const CareerRun& run) {
    // "Collect Reward" statt "Continue" nach einem Sieg mit Preis zum Abholen (0x496240: Art 2 Junkman, 3
    // Samantha oder Magazin-Belohnung; die weitere Bedingung 0x51ba80 ist nicht gelesen).
    bool reward = false;
    if (run.player_won()) {
        reward = run.event().kind == 2 || run.event().kind == 3;
        for (const CareerReward& r : run.event().rewards) reward = reward || r.kind == 1;
    }
    const PostRaceButton leave = {PostRaceAction::Continue, reward ? 0x3d82312bu : 0x2e4350c6u};
    const PostRaceButton stats = {PostRaceAction::Statistics, 0x03b7f8aeu};
    if (!run.is_tournament()) return {leave, stats, {PostRaceAction::Restart, 0x80833fc2u}};
    const PostRaceButton restart_event = {PostRaceAction::RestartEvent, 0x1269c0d9u};
    const PostRaceButton restart_race = {PostRaceAction::RestartRace, 0x4888e03eu};
    if (run.has_next_stage())
        return {{PostRaceAction::QuitTournament, 0x5fca71b2u},
                stats,
                restart_event,
                restart_race,
                {PostRaceAction::NextRace, 0x1c8dfaf9u}};
    return {leave, stats, restart_event, restart_race};
}

bool finish_career_run(Career& career, const CareerRun& run) {
    const bool won = run.player_won();
    if (won)
        career.win_event(run.event().id, run.difficulty());
    else
        career.quit_event(run.event().id);
    return won;
}

}  // namespace nfsu
