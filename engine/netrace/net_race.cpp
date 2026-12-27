#include "netrace/net_race.h"

#include <algorithm>

namespace nfsu::netrace {
namespace {

constexpr double kLongestStep = 1.0 / 30;  // s, a game that was held up catches up in steps in which no line is missed
constexpr double kOldestCar = 1.0;         // s, an older state is not driven up to now, the car would leave the road

int retired_reason(Ending ending) {
    switch (ending) {
        case Ending::BlownEngine:
            return kDragBlownEngine;
        case Ending::Totaled:
            return kDragTotaled;
        case Ending::Disconnected:
            return kDisconnected;
        default:
            return 0;
    }
}

Ending ending_of(const RacerStatus& racer) {
    if (racer.retired == kDragBlownEngine) return Ending::BlownEngine;
    if (racer.retired) return Ending::Totaled;
    return Ending::Finished;
}

}  // namespace

RaceSetup make_race_setup(const NetGame& game) {
    const RacePlan& plan = game.plan().value();
    const uint8_t self = game.self().value();
    RaceSetup s;
    s.track_id = plan.track;
    s.laps = plan.laps;
    s.mode = plan.mode;
    s.reverse = plan.reverse;
    s.knockout = plan.knockout;
    s.difficulty = plan.difficulty;
    s.seed = plan.seed;
    s.traffic_cars = false;
    s.start = self;
    for (size_t i = 0; i < game.players().size(); ++i) {
        const std::optional<NetPlayer>& p = game.players()[i];
        if (!p) continue;
        if (i == self) {
            s.player_car = p->car->car;
            s.upgrades = p->car->upgrades;
        } else {
            s.remotes.push_back({p->name, p->car->car, p->car->upgrades, static_cast<int>(i)});
        }
    }
    return s;
}

NetRace::NetRace(NetGame& game, RaceSimulation& simulation)
    : game_(game), simulation_(simulation), self_(game.self().value()) {
    racers_[self_] = 0;
    size_t next = 1;
    for (const uint8_t player : player_numbers())
        if (player != self_) racers_.at(player) = next++;
    if (game_.is_host()) {
        const RaceConfig& config = simulation_.race().config();
        referee_.emplace(RaceRules{simulation_.race().lap_target(), config.knockout, simulation_.drift() != nullptr},
                         player_numbers());
    }
    game_.report_loaded();
}

std::vector<uint8_t> NetRace::player_numbers() const {
    std::vector<uint8_t> numbers;
    for (size_t i = 0; i < game_.players().size(); ++i)
        if (game_.players()[i]) numbers.push_back(static_cast<uint8_t>(i));
    return numbers;
}

void NetRace::update() {
    advance();
    for (const NetGameEvent& e : game_.take_events()) handle(e);
    if (simulated_ > 0) {
        report_own_race();
        send_own_car();
    }
    if (game_.ended() && !referee_ && !table_.complete) go_on_alone();
    if (referee_) judge();
}

void NetRace::advance() {
    const std::optional<double> clock = game_.race_clock();
    if (!clock) return;
    while (*clock - simulated_ > 0) {
        const double step = (std::min)(*clock - simulated_, kLongestStep);
        simulation_.update(static_cast<float>(step));
        simulated_ += step;
    }
}

void NetRace::handle(const NetGameEvent& event) {
    if (const auto* car = std::get_if<StatePacket::Car>(&event.what)) {
        place_car(event.player, *car);
    } else if (const auto* table = std::get_if<RaceTable>(&event.what)) {
        apply(*table);
    } else if (!referee_) {
        return;
    } else if (const auto* lap = std::get_if<LapReport>(&event.what)) {
        referee_->lap(event.player, *lap);
    } else if (const auto* finish = std::get_if<FinishReport>(&event.what)) {
        referee_->finish(event.player, finish->result);
    }
}

void NetRace::place_car(uint8_t player, const StatePacket::Car& car) {
    const std::optional<size_t> racer = racers_.at(player);
    if (!racer || *racer == 0 || car.race_time <= newest_car_.at(player)) return;
    const double age = simulated_ - to_seconds(car.race_time);
    if (age < -kOldestCar) return;  // nobody is that far ahead of the common clock
    newest_car_.at(player) = car.race_time;
    simulation_.set_remote_state(*racer, car.state, static_cast<float>(std::clamp(age, 0.0, kOldestCar)));
    if (referee_) referee_->seen(player, car.go_time, car.state.max_lap);
}

void NetRace::report_own_race() {
    const RacerStatus& me = simulation_.race().racer(0);
    if (me.max_lap > static_cast<int>(laps_.size())) {
        laps_.push_back({static_cast<uint8_t>(laps_.size() + 1), to_ticks(me.lap_start_time)});
        if (referee_) {
            referee_->lap(self_, laps_.back());
        } else {
            game_.send(laps_.back());
        }
    }
    // The points are complete one step after the finish, and with them the style points.
    if (finish_ || !me.finished || me.knocked_out || !simulation_.style().finished()) return;
    finish_ = FinishReport{own_result()};
    if (referee_) {
        referee_->finish(self_, finish_->result);
    } else {
        game_.send(*finish_);
    }
}

PlayerResult NetRace::own_result() const {
    const RacerStatus& me = simulation_.race().racer(0);
    PlayerResult r;
    r.ending = ending_of(me);
    r.time = to_ticks(me.finish_time);
    r.best_lap = to_ticks(me.best_lap);
    if (simulation_.drift()) r.points = simulation_.drift()->total();
    if (const DragRace* drag = simulation_.drag()) {
        const DragCar& car = drag->car(0);
        r.top_speed = car.top_speed;
        r.shifts = static_cast<uint8_t>((std::min)(car.shifts, 255));
        r.perfect_shifts = static_cast<uint8_t>((std::min)(car.perfect, 255));
    }
    return r;
}

void NetRace::send_own_car() {
    game_.set_car({to_ticks(simulated_), to_ticks(simulation_.race().race_time()), simulation_.own_state()});
}

void NetRace::judge() {
    const uint32_t now = to_ticks(simulation_.race().race_time());
    if (game_.is_host()) {
        referee_->seen(self_, now, simulation_.race().racer(0).max_lap);
        for (const uint8_t player : player_numbers())
            if (game_.players().at(player)->gone) referee_->left(player, now);
    }
    if (!referee_->take_change()) return;
    if (game_.is_host()) game_.send(referee_->table());
    apply(referee_->table());
}

// The host is gone, and with him everybody whose race was still open. This game drives its race to the end.
void NetRace::go_on_alone() {
    const RaceConfig& config = simulation_.race().config();
    referee_.emplace(RaceRules{simulation_.race().lap_target(), config.knockout, simulation_.drift() != nullptr},
                     player_numbers());
    const uint32_t now = to_ticks(simulation_.race().race_time());
    for (const uint8_t player : player_numbers()) {
        const std::optional<PlayerResult>& known = table_.players.at(player);
        if (known && known->ending != Ending::Running) {
            referee_->adopt(player, *known);
        } else if (player != self_) {
            referee_->left(player, now);
        }
    }
    for (const LapReport& lap : laps_) referee_->lap(self_, lap);
    if (finish_) referee_->finish(self_, finish_->result);
}

void NetRace::apply(const RaceTable& table) {
    table_ = table;
    for (size_t player = 0; player < table.players.size(); ++player) {
        const std::optional<PlayerResult>& result = table.players[player];
        const std::optional<size_t> racer = racers_[player];
        if (!result || !racer || result->ending == Ending::Running) continue;
        RaceOutcome outcome;
        outcome.place = result->place;
        outcome.time = to_seconds(result->time);
        outcome.best_lap = to_seconds(result->best_lap);
        outcome.knocked_out = result->ending == Ending::KnockedOut;
        outcome.retired = retired_reason(result->ending);
        simulation_.set_outcome(*racer, outcome);
        if (*racer != 0) simulation_.set_remote_points(*racer, result->points);
    }
}

}  // namespace nfsu::netrace
