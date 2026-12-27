// Messages of a race between games, the common clock and the decisions of the host (engine/netrace).
#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "check.h"
#include "core/xorshift.h"
#include "netrace/race_messages.h"
#include "netrace/race_referee.h"
#include "netrace/shared_clock.h"

using namespace nfsu;
using namespace nfsu::netrace;
using nfsu::test::check;

namespace {

CarDescription some_car() {
    CarDescription car;
    car.car = "RX7";
    car.paint = "GLOSS_L1_COLOR01";
    car.upgrades = UpgradeSpec::all(2);
    car.upgrades.junkman[3] = true;
    car.parts = {{uint8_t{7}, 0x12345678u}, {uint8_t{19}, 0xffffffffu}};
    return car;
}

StatePacket some_state() {
    StatePacket packet;
    packet.sent = 4000;
    packet.latency = 200;
    packet.echo[2] = {77, 5};
    CarReport& car = packet.car.emplace();
    car.race_time = 12345;
    car.go_time = 2345;
    car.state.motion.position = {100.5f, -2000.25f, 12};
    car.state.motion.velocity = {30, 4, -1};
    car.state.motion.rpm = 6500;
    car.state.motion.gear = -1;
    car.state.controls.throttle = 1;
    car.state.controls.steer = -0.5f;
    car.state.lap = -1;
    car.state.progress = -0.25f;
    return packet;
}

std::vector<Message> one_of_each() {
    RacePlan plan;
    plan.track = 1301;
    plan.laps = 3;
    plan.mode = DriveMode::Drift;
    plan.seed = 99;
    PlayerResult result;
    result.ending = Ending::Finished;
    result.place = 2;
    result.time = 400000;
    result.points = 1234.5f;
    RaceTable table;
    table.players[1] = result;
    table.players[3].emplace();
    return {some_car(),          Entrant{2, "Boss", some_car()}, plan,  Loaded{},    StartSignal{123456},
            LapReport{2, 98765}, FinishReport{result},           table, TableSeen{}, RoomPlan{plan}};
}

RaceRules rules(int laps) {
    RaceRules r;
    r.laps = laps;
    return r;
}

PlayerResult home(uint32_t time, float points = 0) {
    PlayerResult r;
    r.ending = Ending::Finished;
    r.time = time;
    r.points = points;
    return r;
}

int place_of(const RaceReferee& referee, uint8_t player) {
    return referee.table().players.at(player)->place;
}

Ending ending_of(const RaceReferee& referee, uint8_t player) {
    return referee.table().players.at(player)->ending;
}

}  // namespace

NFSU_TEST(net_race_messages) {
    for (const Message& m : one_of_each()) {
        const std::vector<uint8_t> data = encode(m);
        const auto back = decode(data);
        const std::string kind = "message " + std::to_string(m.index());
        check(back && back->index() == m.index() && encode(*back) == data, kind + " survives the way there");
        check(data.size() <= net::kMaxPayloadBytes, kind + " fits into a packet");
    }
    const std::vector<uint8_t> data = encode_state(some_state());
    const auto state = decode_state(data);
    check(state && state->car && encode_state(*state) == data, "and so does the state of a car");
    if (!state || !state->car) return;
    check(state->car->state.motion.gear == -1 && state->car->state.lap == -1, "with reverse gear and before the line");
    check(state->echo[2].sent == 77 && state->car->go_time == 2345, "and the times");
}

NFSU_TEST(net_race_broken_messages) {
    std::vector<std::vector<uint8_t>> all;
    for (const Message& m : one_of_each()) all.push_back(encode(m));
    for (const std::vector<uint8_t>& data : all) {
        for (size_t n = 0; n < data.size(); ++n)
            check(!decode({data.begin(), data.begin() + static_cast<std::ptrdiff_t>(n)}), "a cut message is refused");
        std::vector<uint8_t> longer = data;
        longer.push_back(0);
        check(!decode(longer), "and one that is too long");
    }
    uint32_t seed = 4711;
    const std::vector<uint8_t> good = encode_state(some_state());
    for (int i = 0; i < 20000; ++i) {
        std::vector<uint8_t> data = i % 2 ? good : all[xorshift_next(seed) % all.size()];
        data[xorshift_next(seed) % data.size()] = static_cast<uint8_t>(xorshift_next(seed));
        if (i % 2 == 0) {
            (void)decode(data);
            continue;
        }
        const auto state = decode_state(data);
        if (!state || !state->car) continue;
        const VehicleMotion& m = state->car->state.motion;
        const float sum = m.position.x + m.velocity.y + m.spin.z + m.rpm + m.forward.x + m.left.y;
        const bool bounded = std::fabs(sum) < 1e6f;  // false for NaN
        if (!bounded) check(false, "a number without limits came through");
    }
    StatePacket bad = some_state();
    bad.car->state.motion.position.x = std::numeric_limits<float>::quiet_NaN();
    check(!decode_state(encode_state(bad)), "no position that is not a number");
    bad = some_state();
    bad.car->state.motion.left = bad.car->state.motion.forward;
    check(!decode_state(encode_state(bad)), "no car without a direction");
    CarDescription car = some_car();
    car.car = "../RX7";
    check(!decode(encode(car)), "a car name is no path");
}

NFSU_TEST(net_race_clock) {
    SharedClock clock;
    uint32_t seed = 5;
    // The clock of the host is 50000 ticks ahead, one way takes 400 to 700 ticks.
    for (uint32_t now = 1000; !clock.good(); now += 400) {
        const uint32_t there = 400 + xorshift_next(seed) % 300, back = 400 + xorshift_next(seed) % 300;
        StatePacket packet;
        packet.sent = now + 50000 + there + 100;
        clock.answer(packet, {now, 100}, now + there + 100 + back);
    }
    check(clock.offset() > 50000 - 150 && clock.offset() < 50000 + 150,
          "both clocks agree to a few hundredths: " + std::to_string(clock.offset()));
    check(clock.latency() >= 400 && clock.latency() <= 700, "the latency is known");
    const int64_t before = clock.offset();
    StatePacket forged;
    forged.sent = 1;
    clock.answer(forged, {900000, 0}, 1000);
    clock.answer(forged, {500, 900000}, 1000);
    check(clock.offset() == before, "an echo from the future is ignored");
}

NFSU_TEST(net_race_referee) {
    RaceReferee race(rules(2), {0, 1, 2});
    check(race.take_change() && !race.take_change(), "the first table is new, once");
    race.finish(1, home(1000));
    check(ending_of(race, 1) == Ending::Running, "nobody finishes without laps");
    for (const uint8_t player : {uint8_t{0}, uint8_t{1}}) race.lap(player, {1, 1000}), race.lap(player, {2, 2000});
    race.lap(0, {2, 1500});
    race.finish(0, home(2010));
    check(place_of(race, 0) == 1 && !race.table().complete, "the first message gets the first place for now");
    race.finish(1, home(2005));
    check(place_of(race, 1) == 1 && place_of(race, 0) == 2, "but the faster time wins");
    race.finish(1, home(1));
    check(race.table().players[1]->time == 2005, "a result is final");
    race.left(0, 9000);
    check(ending_of(race, 0) == Ending::Finished, "who leaves after the finish keeps the place");
    race.left(2, 9000);
    check(ending_of(race, 2) == Ending::Disconnected && place_of(race, 2) == 3 && race.table().complete,
          "who leaves before it is last, and the race is over");

    RaceRules by_points = rules(1);
    by_points.by_points = true;
    RaceReferee drift(by_points, {0, 1});
    for (const uint8_t player : {uint8_t{0}, uint8_t{1}}) drift.lap(player, {1, 1000});
    drift.finish(0, home(1000, 500));
    drift.finish(1, home(1200, 800));
    check(place_of(drift, 1) == 1 && place_of(drift, 0) == 2, "drift goes by points");
}

NFSU_TEST(net_race_referee_knockout) {
    RaceRules knockout = rules(3);
    knockout.knockout = true;
    RaceReferee race(knockout, {0, 1, 2, 3});
    race.lap(0, {1, 1000});
    race.lap(1, {1, 1100});
    race.lap(2, {1, 1300});
    race.seen(3, 1250, 0);
    check(ending_of(race, 3) == Ending::Running, "the last one may have a report under way");
    race.lap(3, {1, 1200});
    check(ending_of(race, 2) == Ending::KnockedOut && place_of(race, 2) == 4, "the slowest of lap 1 is out");
    race.lap(3, {2, 2000});
    race.lap(0, {2, 2100});
    race.seen(1, 2050, 1);
    check(ending_of(race, 1) == Ending::Running, "seen before the time that counts");
    race.seen(1, 2101, 1);
    check(ending_of(race, 1) == Ending::KnockedOut && place_of(race, 1) == 3, "seen after it without the lap: out");
    race.lap(0, {3, 3000});
    race.finish(0, home(3000));
    race.lap(3, {3, 2990});
    race.finish(3, home(2990));
    check(ending_of(race, 0) == Ending::KnockedOut && place_of(race, 0) == 2,
          "a finish that was slower than another one is none");
    check(ending_of(race, 3) == Ending::Finished && place_of(race, 3) == 1 && race.table().complete, "one is left");
}
