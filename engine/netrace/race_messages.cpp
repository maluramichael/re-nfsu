#include "netrace/race_messages.h"

#include <algorithm>
#include <cmath>

#include "net/clean_name.h"
#include "netrace/field_codec.h"

namespace nfsu::netrace {
namespace {

// Limits of what a car can do, wide enough for everything that happens in a race.
constexpr float kMaxCoordinate = 20000;  // m
constexpr float kMaxSpeed = 250;         // m/s
constexpr float kMaxSpin = 1000;         // angular momentum
constexpr float kMaxWheelSpeed = 2000;   // rad/s
constexpr float kMaxRpm = 30000;
constexpr float kMaxProgress = 200;  // laps
constexpr float kMaxPoints = 1e8f;
constexpr uint8_t kMaxLaps = 99;
constexpr uint8_t kMaxGear = 8;
constexpr uint8_t kMaxUpgradeLevel = 3;
constexpr uint8_t kMaxDifficulty = 2;
constexpr uint8_t kMaxParts = 100;
constexpr size_t kMaxIdentifier = 40;

template <class T>
constexpr uint8_t kTypeOf = 0;
template <>
constexpr uint8_t kTypeOf<CarDescription> = 1;
template <>
constexpr uint8_t kTypeOf<Entrant> = 2;
template <>
constexpr uint8_t kTypeOf<RacePlan> = 3;
template <>
constexpr uint8_t kTypeOf<Loaded> = 4;
template <>
constexpr uint8_t kTypeOf<StartSignal> = 5;
template <>
constexpr uint8_t kTypeOf<LapReport> = 6;
template <>
constexpr uint8_t kTypeOf<FinishReport> = 7;
template <>
constexpr uint8_t kTypeOf<RaceTable> = 8;
template <>
constexpr uint8_t kTypeOf<TableSeen> = 9;
template <>
constexpr uint8_t kTypeOf<RoomPlan> = 10;

void write(FieldWriter& w, const CarDescription& c) {
    w.text(c.car);
    w.text(c.paint);
    w.text(c.rim);
    for (const int level : c.upgrades.level) w.u8(static_cast<uint8_t>(level));
    for (const bool unique : c.upgrades.junkman) w.u8(unique ? 1 : 0);
    const size_t parts = (std::min)(c.parts.size(), size_t{kMaxParts});
    w.u8(static_cast<uint8_t>(parts));
    for (size_t i = 0; i < parts; ++i) {
        w.u8(c.parts[i].first);
        w.u32(c.parts[i].second);
    }
    w.u32(c.reputation);
}

void read(FieldReader& r, CarDescription& c) {
    c.car = r.identifier(kMaxIdentifier);
    c.paint = r.identifier(kMaxIdentifier);
    c.rim = r.identifier(kMaxIdentifier);
    for (int& level : c.upgrades.level) level = r.up_to(kMaxUpgradeLevel);
    for (bool& unique : c.upgrades.junkman) unique = r.flag();
    const uint8_t parts = r.up_to(kMaxParts);
    for (uint8_t i = 0; i < parts && r.ok(); ++i) {
        const uint8_t slot = r.u8();
        c.parts.emplace_back(slot, r.u32());
    }
    c.reputation = r.u32();
    if (c.car.empty() || c.reputation > uint32_t{kHighestReputation}) r.reject();
}

void write(FieldWriter& w, const Entrant& e) {
    w.u8(e.player);
    w.text(e.name);
    write(w, e.car);
}

void read(FieldReader& r, Entrant& e) {
    e.player = r.up_to(net::kMaxPlayers - 1);
    e.name = net::clean_name(r.text(), net::kMaxPlayerNameBytes);
    read(r, e.car);
}

void write(FieldWriter& w, const RacePlan& p) {
    w.u16(p.track);
    w.u8(p.laps);
    w.u8(static_cast<uint8_t>(p.mode));
    w.u8(p.reverse ? 1 : 0);
    w.u8(p.knockout ? 1 : 0);
    w.u8(p.sprint ? 1 : 0);
    w.u8(p.difficulty);
    w.u32(p.seed);
}

void read(FieldReader& r, RacePlan& p) {
    p.track = r.u16();
    p.laps = r.up_to(kMaxLaps);
    p.mode = r.one_of<DriveMode::Drift>();
    p.reverse = r.flag();
    p.knockout = r.flag();
    p.sprint = r.flag();
    p.difficulty = r.up_to(kMaxDifficulty);
    p.seed = r.u32();
    if (p.laps == 0) r.reject();
}

void write(FieldWriter& w, const RoomPlan& room) {
    write(w, room.plan);
}

void read(FieldReader& r, RoomPlan& room) {
    read(r, room.plan);
}

void write(FieldWriter& /*w*/, const Loaded& /*message*/) {}
void read(FieldReader& /*r*/, Loaded& /*message*/) {}
void write(FieldWriter& /*w*/, const TableSeen& /*message*/) {}
void read(FieldReader& /*r*/, TableSeen& /*message*/) {}

void write(FieldWriter& w, const StartSignal& s) {
    w.u32(s.at);
}

void read(FieldReader& r, StartSignal& s) {
    s.at = r.u32();
}

void write(FieldWriter& w, const LapReport& l) {
    w.u8(l.lap);
    w.u32(l.time);
}

void read(FieldReader& r, LapReport& l) {
    l.lap = r.up_to(kMaxLaps);
    l.time = r.u32();
}

void write(FieldWriter& w, const PlayerResult& p) {
    w.u8(static_cast<uint8_t>(p.ending));
    w.u8(p.place);
    w.u32(p.time);
    w.u32(p.best_lap);
    w.real(p.points);
    w.real(p.top_speed);
    w.u8(p.shifts);
    w.u8(p.perfect_shifts);
}

void read(FieldReader& r, PlayerResult& p) {
    p.ending = r.one_of<Ending::Disconnected>();
    p.place = r.up_to(net::kMaxPlayers);
    p.time = r.u32();
    p.best_lap = r.u32();
    p.points = r.real(kMaxPoints);
    p.top_speed = r.real(kMaxSpeed);
    p.shifts = r.u8();
    p.perfect_shifts = r.u8();
}

void write(FieldWriter& w, const FinishReport& f) {
    write(w, f.result);
}

void read(FieldReader& r, FinishReport& f) {
    read(r, f.result);
}

void write(FieldWriter& w, const RaceTable& t) {
    w.u8(t.complete ? 1 : 0);
    for (const std::optional<PlayerResult>& p : t.players) {
        w.u8(p ? 1 : 0);
        if (p) write(w, *p);
    }
}

void read(FieldReader& r, RaceTable& t) {
    t.complete = r.flag();
    for (std::optional<PlayerResult>& p : t.players)
        if (r.flag()) read(r, p.emplace());
}

// Tries the type at I and, if it is another one, the next. The end needs no parameters, MSVC 2017 warns about that.
template <size_t I = 0>
std::optional<Message> decode_as([[maybe_unused]] uint8_t type, [[maybe_unused]] FieldReader& r) {
    if constexpr (I == std::variant_size_v<Message>) {
        return std::nullopt;
    } else {
        using T = std::variant_alternative_t<I, Message>;
        if (type != kTypeOf<T>) return decode_as<I + 1>(type, r);
        T message;
        read(r, message);
        if (!r.complete()) return std::nullopt;
        return Message(std::move(message));
    }
}

void write(FieldWriter& w, Vec3 v) {
    w.real(v.x);
    w.real(v.y);
    w.real(v.z);
}

Vec3 read_vector(FieldReader& r, float limit) {
    Vec3 v;
    v.x = r.real(limit);
    v.y = r.real(limit);
    v.z = r.real(limit);
    return v;
}

void write_axis(FieldWriter& w, Vec3 v) {
    w.unit(v.x);
    w.unit(v.y);
    w.unit(v.z);
}

Vec3 read_axis(FieldReader& r) {
    Vec3 v;
    v.x = r.unit();
    v.y = r.unit();
    v.z = r.unit();
    return v;
}

void write(FieldWriter& w, const VehicleMotion& m) {
    write(w, m.position);
    write(w, m.velocity);
    write(w, m.spin);
    write_axis(w, m.forward);
    write_axis(w, m.left);
    for (const float speed : m.wheel_speed) w.real(speed);
    w.real(m.rpm);
    w.u8(static_cast<uint8_t>(m.gear + 1));
    w.u8(m.nitrous ? 1 : 0);
}

void read(FieldReader& r, VehicleMotion& m) {
    m.position = read_vector(r, kMaxCoordinate);
    m.velocity = read_vector(r, kMaxSpeed);
    m.spin = read_vector(r, kMaxSpin);
    m.forward = read_axis(r);
    m.left = read_axis(r);
    for (float& speed : m.wheel_speed) speed = r.real(kMaxWheelSpeed);
    m.rpm = r.real(kMaxRpm);
    m.gear = int{r.up_to(kMaxGear)} - 1;
    m.nitrous = r.flag();
    if (!square_axes(m.forward, m.left)) r.reject();
}

void write(FieldWriter& w, const VehicleControls& c) {
    w.unit(c.throttle);
    w.unit(c.brake);
    w.unit(c.steer);
    w.unit(c.handbrake);
    w.unit(c.clutch);
    w.u8(c.automatic ? 1 : 0);
    w.u8(c.shift_assist ? 1 : 0);
}

void read(FieldReader& r, VehicleControls& c) {
    c.throttle = r.unit();
    c.brake = r.unit();
    c.steer = r.unit();
    c.handbrake = r.unit();
    c.clutch = r.unit();
    c.automatic = r.flag();
    c.shift_assist = r.flag();
}

void write(FieldWriter& w, const RemoteState& s) {
    write(w, s.motion);
    write(w, s.controls);
    w.u8(static_cast<uint8_t>((std::max)(s.lap, -1) + 1));
    w.u8(static_cast<uint8_t>(s.max_lap));
    w.real(s.progress);
    w.real(s.points);
}

void read(FieldReader& r, RemoteState& s) {
    read(r, s.motion);
    read(r, s.controls);
    s.lap = int{r.up_to(kMaxLaps + 1)} - 1;
    s.max_lap = r.up_to(kMaxLaps);
    s.progress = r.real(kMaxProgress);
    s.points = r.real(kMaxPoints);
}

}  // namespace

uint32_t to_ticks(double seconds) {
    return static_cast<uint32_t>(std::llround((std::max)(seconds, 0.0) * kTicksPerSecond));
}

double to_seconds(uint32_t ticks) {
    return ticks / kTicksPerSecond;
}

std::vector<uint8_t> encode(const Message& message) {
    FieldWriter w;
    std::visit(
        [&w](const auto& m) {
            w.u8(kTypeOf<std::decay_t<decltype(m)>>);
            write(w, m);
        },
        message);
    return w.take();
}

std::optional<Message> decode(const std::vector<uint8_t>& data) {
    FieldReader r(data);
    const uint8_t type = r.u8();
    return decode_as(type, r);
}

std::vector<uint8_t> encode_state(const StatePacket& packet) {
    FieldWriter w;
    w.u32(packet.sent);
    w.u32(packet.latency);
    for (const ClockEcho& e : packet.echo) {
        w.u32(e.sent);
        w.u32(e.held);
    }
    w.u8(packet.car ? 1 : 0);
    if (packet.car) {
        w.u32(packet.car->race_time);
        w.u32(packet.car->go_time);
        write(w, packet.car->state);
    }
    return w.take();
}

std::optional<StatePacket> decode_state(const std::vector<uint8_t>& data) {
    FieldReader r(data);
    StatePacket packet;
    packet.sent = r.u32();
    packet.latency = r.u32();
    for (ClockEcho& e : packet.echo) {
        e.sent = r.u32();
        e.held = r.u32();
    }
    if (r.flag()) {
        CarReport& car = packet.car.emplace();
        car.race_time = r.u32();
        car.go_time = r.u32();
        read(r, car.state);
    }
    if (!r.complete()) return std::nullopt;
    return packet;
}

}  // namespace nfsu::netrace
