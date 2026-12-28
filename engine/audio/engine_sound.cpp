#include "audio/engine_sound.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
#include <utility>

#include "audio/game_sounds.h"
#include "audio/hearing.h"
#include "core/log.h"

namespace nfsu::audio {
namespace {

constexpr float kStep = 1.0f / 60.0f;  // the original steps once per frame
constexpr float kTickMs = 10.0f;       // sound server 0x651edf
constexpr int kFullVolume = 0x7fff;
constexpr int kPitchRange = 0x3fff;
constexpr int kAngles = 1024;
constexpr float kHalfPi = 1.57079633f;
constexpr float kPi = 3.14159265f;

// Shifting (0x5292b0, 0x5293e0, 0x529530).
constexpr float kShiftMinRpm = 3000;  // 0x6b65d0
constexpr float kLoadCutMs = 50, kLoadBackMs = 10;
constexpr float kBlipLoad = 100, kBlipLoadMs = 215;  // 0x6f80f4, 0x6f80f8
constexpr float kFirstGearShare = 0.7f;              // 0x6cca04, blip in first gear
constexpr float kMaxJoinMs = 800;
constexpr float kOpponentHoldMs = 300;  // 0x523990, 0x523a70

// Throttle and the build-up of volume at high speed (0x52c3f0, 0x523c30, 0x529ea0).
constexpr float kThrottleOn = 0.3f;                         // 0x6ccac0
constexpr int kOpponentThrottleFrames = 30;                 // 0.5 s an opponent has to stay on or off the throttle
constexpr float kSurgeRpmLow = 5000, kSurgeRpmHigh = 6000;  // 0x6b6644: up to second gear, above it
constexpr int kSurgeOffFrames = 30;                         // 0.5 s, 0x6b6674
constexpr float kSurgeShiftTarget = 0.65f;                  // 0x6b6670
constexpr float kSurgeKnee = 0.7f, kSurgeStepDown = 0.1f;   // 0x6b666c, 0x6b6668

// Opponents: reach in m to the front, sides and back of the listener (0x6f4260), sound at 343 m/s.
constexpr float kNear = 2;
constexpr float kReachFront = 150, kReachSide = 120, kReachBack = 100;
constexpr float kSpeedOfSound = 343, kDopplerScale = 1.2f;
constexpr float kMaxDopplerSpeed = 120;                // own value: a car that is put back on the road jumps
constexpr int kDetuneStep = 500, kDetuneRange = 2000;  // 0x5234c0
constexpr float kPanWidth = 0.7f;                      // own value: how far a car at the side leaves the middle

// Reflection in a tunnel (0x52b700, 0x52bc50).
constexpr float kReflectionFadeMs = 500;
constexpr int kReflectionPitch = -300;
constexpr int kReflectionLoad = 1024;  // always under full load

// Own value: our mixer adds up all sounds at their recorded level. As loud as the single loop was before.
constexpr float kEngineLevel = 0.3f;

// Falls from 1 to 0 like a cosine, i out of 512 (table 0x6f7220).
float fade(int i) {
    return std::cos(float(std::clamp(i, 0, 511)) / 512.0f * kHalfPi);
}

// Curve of the reach: 0 near, 1 at the end (0x52e26c).
float reach_volume(float meters, float reach) {
    const float s = std::clamp((meters - kNear) / (reach - kNear), 0.0f, 1.0f) * kHalfPi;
    return (1.0f - std::sin(s)) * std::cos(s);
}

float size(Vec3 v) {
    return std::sqrt(dot(v, v));
}

int whole(float v) {
    return static_cast<int>(v);
}

}  // namespace

// --- Glide -----------------------------------------------------------------------------------

void Glide::start(float from, float to, float ms, Shape shape) {
    from_ = value_ = from;
    to_ = to;
    seconds_ = ms > 0 ? ms * 0.001f : 0.01f;
    time_ = 0;
    shape_ = shape;
    done_ = false;
}

float Glide::step(float dt) {
    if (done_) return value_;
    time_ += dt;
    if (time_ > seconds_) {
        done_ = true;
        return value_ = to_;
    }
    float t = time_ / seconds_;
    if (shape_ == Shape::SlowStart) t = t * t;
    if (shape_ == Shape::SlowEnd) t = 1 - (1 - t) * (1 - t);
    return value_ = from_ + (to_ - from_) * t;
}

// --- One car ---------------------------------------------------------------------------------

void EngineSound::update(const EngineDrive& in, int view_angle, float dt) {
    if (first_) {
        first_ = false;
        gear_ = in.gear;
        tone_.rpm = in.rpm;
        step(in, view_angle);
    }
    rest_ += dt;
    while (rest_ >= kStep * 0.999f) {
        rest_ -= kStep;
        step(in, view_angle);
    }
    rest_ = (std::max)(rest_, 0.0f);
}

void EngineSound::step(const EngineDrive& in, int view_angle) {
    follow_throttle(in.throttle);
    if (in.gear != gear_) gear_changed(in.gear);
    advance_shift(in);
    update_load(in);
    if (shift_ == Shift::None) {
        tone_.rpm = in.rpm;
    } else {
        if (shift_ == Shift::UpJoin || shift_ == Shift::DownJoin) rpm_.aim(in.rpm);
        tone_.rpm = rpm_.step(kStep);
    }
    update_surge(in);
    push_.step(kStep);
    update_volume(view_angle);
}

void EngineSound::fill_load(float value) {
    loads_.fill(value);
    load_count_ = loads_.size();
}

void EngineSound::follow_throttle(float throttle) {
    const bool on = throttle > kThrottleOn;
    if (!opponent_) {
        throttle_frames_ = on == on_throttle_ ? throttle_frames_ + 1 : 0;
        on_throttle_ = on;
        return;
    }
    throttle_frames_ = on == on_throttle_ ? 0 : throttle_frames_ + 1;
    if (throttle_frames_ > kOpponentThrottleFrames) {
        on_throttle_ = on;
        throttle_frames_ = 0;
    }
}

void EngineSound::gear_changed(int gear) {
    const bool up = gear > gear_;
    gear_ = gear;
    if (!up && gear == 1) return;  // into neutral
    shift_ = Shift::None;
    fill_load(tone_.load);
    if (up && !opponent_ && tone_.rpm < kShiftMinRpm) return;
    shift_ = up ? Shift::UpDrop : Shift::DownDrop;
    load_.start(tone_.load, 0, kLoadCutMs);
    if (opponent_)
        rpm_.start(tone_.rpm, tone_.rpm, kOpponentHoldMs);
    else if (up)
        rpm_.start(tone_.rpm, tone_.rpm - float(info_.up_drop), float(info_.up_drop_ms));
    else
        rpm_.start(tone_.rpm, tone_.rpm - float(info_.down_drop), float(info_.down_drop_ms));
}

// When one part of a shift is over the next one starts.
void EngineSound::advance_shift(const EngineDrive& in) {
    if (shift_ == Shift::None || !rpm_.done()) return;
    const float share = gear_ < 3 ? kFirstGearShare : 1.0f;
    switch (shift_) {
        case Shift::UpDrop:
            shift_ = Shift::UpJoin;
            rpm_.start(in.rpm + float(info_.up_over), in.rpm, float(info_.up_over_ms));
            load_.start(tone_.load, in.torque, kLoadBackMs);
            push_.start(info_.up_push, 0, float(info_.up_push_ms));
            if (surge_state_ != Surge::Held && high_speed(gear_)) {
                surge_state_ = Surge::Held;
                surge_.start(surge_.value(), surge_.value(), 0);
            }
            break;
        case Shift::DownDrop:
            shift_ = Shift::DownBlip;
            rpm_.start(tone_.rpm, in.rpm + float(info_.down_blip), float(whole(float(info_.down_blip_ms) * share)),
                       Glide::Shape::SlowEnd);
            load_.start(tone_.load, kBlipLoad, kBlipLoadMs);
            if (surge_state_ != Surge::Held && high_speed(gear_)) {
                surge_state_ = Surge::Shifting;
                surge_.start(surge_.value(), kSurgeShiftTarget, kBlipLoadMs);
            }
            break;
        case Shift::DownBlip:
            shift_ = Shift::DownFall;
            rpm_.start(tone_.rpm, tone_.rpm - float(info_.down_fall), float(whole(float(info_.down_fall_ms) * share)),
                       Glide::Shape::SlowStart);
            load_.start(kBlipLoad, 0, kBlipLoadMs);
            break;
        case Shift::DownFall:
            shift_ = Shift::DownJoin;
            rpm_.start(tone_.rpm, in.rpm,
                       std::clamp(std::fabs(tone_.rpm - in.rpm) * info_.down_join, 0.0f, kMaxJoinMs));
            fill_load(in.torque);
            break;
        case Shift::UpJoin:
            fill_load(load_.value());
            shift_ = Shift::None;
            break;
        case Shift::DownJoin:
        case Shift::None:
            shift_ = Shift::None;
            break;
    }
}

// Normally the mean of ten frames, during a shift the glide (0x527080, opponents 0x523b30).
void EngineSound::update_load(const EngineDrive& in) {
    if (shift_ == Shift::None || shift_ == Shift::DownJoin) {
        const float now = opponent_ ? (on_throttle_ ? 100.0f : 0.0f) : std::clamp(in.throttle, 0.0f, 1.0f) * 100.0f;
        loads_[load_next_] = now;
        load_next_ = (load_next_ + 1) % loads_.size();
        load_count_ = (std::min)(load_count_ + 1, loads_.size());
        float sum = 0;
        // Not full yet only at the start, when the ring is filled from its beginning.
        for (size_t i = 0; i < load_count_; ++i) sum += loads_[i];
        tone_.load = sum / float(load_count_);
        return;
    }
    if (shift_ == Shift::UpJoin) load_.aim(in.torque);
    tone_.load = load_.step(kStep);
    if (shift_ != Shift::UpDrop && shift_ != Shift::UpJoin) fill_load(tone_.load);
}

bool EngineSound::high_speed(int gear) const {
    return tone_.rpm >= (gear < 4 ? kSurgeRpmLow : kSurgeRpmHigh);
}

void EngineSound::raise_surge(float from, const EngineDrive& in) {
    const float ms = float(info_.surge_seconds) * 1000.0f / (std::max)(0.01f, in.ratio);
    surge_state_ = Surge::Rising;
    surge_.start(from, 1, float(whole((1 - from) * ms)));
}

// At high speed under load both volumes grow slowly, faster in low gears (0x529ea0).
void EngineSound::update_surge(const EngineDrive& in) {
    const float now = surge_.value();
    switch (surge_state_) {
        case Surge::Start:
            raise_surge(now, in);
            break;
        case Surge::Held:
            raise_surge(std::clamp(now - info_.surge_shift, 0.0f, 1.0f), in);
            break;
        case Surge::Shifting:
            if (surge_.done()) surge_state_ = Surge::Start;
            break;
        case Surge::Falling:
            if (high_speed(gear_) && on_throttle_) raise_surge(now, in);
            break;
        case Surge::Rising: {
            const bool closed = !on_throttle_ && (opponent_ || throttle_frames_ > kSurgeOffFrames);
            if (high_speed(gear_) && !closed) break;
            const float from = std::clamp(now > kSurgeKnee ? now - kSurgeStepDown : now, 0.0f, 1.0f);
            surge_state_ = Surge::Falling;
            surge_.start(from, 0, float(whole(float(info_.surge_fall_ms) * from)));
            break;
        }
    }
    surge_.step(kStep);
}

// 0x529cd0, opponents 0x5235a0.
void EngineSound::update_volume(int view_angle) {
    const int angle = std::clamp(view_angle, 0, kAngles);
    const float add = surge_.value() * info_.surge_volume;
    const float exhaust = float(info_.exhaust_volume) * fade(angle / 2) + add;
    float engine = float(info_.engine_volume) * fade((kAngles - angle) / 2) + add;
    if (exhaust > engine) engine += (exhaust - engine) * info_.surge_engine * surge_.value();
    const float push = 1 + push_.value();
    tone_.engine_volume = std::clamp(whole(engine * push), 0, kFullVolume);
    tone_.exhaust_volume = std::clamp(whole(exhaust * push), 0, kFullVolume);
}

// --- Several cars ----------------------------------------------------------------------------

float engine_distance_volume(float meters, float angle) {
    // Between two of the four directions the volumes are mixed linearly.
    const float quarter = std::clamp(std::fabs(std::remainder(angle, 2 * kPi)) / kHalfPi, 0.0f, 2.0f);
    const float side = reach_volume(meters, kReachSide);
    if (quarter <= 1) return reach_volume(meters, kReachFront) * (1 - quarter) + side * quarter;
    return side * (2 - quarter) + reach_volume(meters, kReachBack) * (quarter - 1);
}

float engine_doppler(float speed) {
    return kSpeedOfSound / (kSpeedOfSound + kDopplerScale * std::clamp(speed, -kMaxDopplerSpeed, kMaxDopplerSpeed));
}

std::vector<EngineBankChoice> choose_engine_banks(const std::vector<EngineCar>& cars) {
    std::vector<EngineBankChoice> out;
    if (cars.empty()) return out;
    const EngineBankChoice own{cars[0].family, cars[0].level};
    const EngineCar* other = nullptr;
    for (const EngineCar& c : cars)
        if (c.family != own.family && (!other || c.level > other->level)) other = &c;
    const EngineBankChoice extra = other ? EngineBankChoice{other->family, other->level} : own;
    out.push_back(own);
    bool second = false;
    for (size_t i = 1; i < cars.size(); ++i) {
        const bool strange = cars[i].family != own.family && cars[i].family != extra.family;
        const bool take_other = strange ? second : cars[i].family != own.family;
        if (strange) second = !second;
        out.push_back(take_other ? extra : own);
    }
    return out;
}

std::shared_ptr<const EngineSounds::Bank> EngineSounds::load_bank(const std::string& path) {
    try {
        auto bank = std::make_shared<Bank>();
        bank->patch = SoundPatch::load(path);
        const SoundBank samples = SoundBank::load(path);
        for (const BankSample& s : samples.samples()) {
            if (bank->samples.size() <= s.slot) bank->samples.resize(size_t(s.slot) + 1);
            bank->samples[s.slot] = std::make_shared<PcmSound>(samples.decode(s));
        }
        return bank;
    } catch (const std::exception& e) {
        log_line("Engine sound: %s", e.what());
        return nullptr;
    }
}

EngineSounds::EngineSounds(Mixer& mixer, const std::string& game_dir, const std::vector<EngineCar>& cars)
    : mixer_(mixer) {
    std::map<std::string, std::shared_ptr<const Bank>> loaded;
    const std::vector<EngineBankChoice> choice = choose_engine_banks(cars);
    for (size_t i = 0; i < cars.size(); ++i) {
        Car car{EngineSound(cars[i].info, i != 0), cars[i].info, 0, {}, -1};
        if (i != 0) car.detune = int(i) * kDetuneStep % kDetuneRange;
        const int family = std::clamp(choice[i].family, 0, 3), level = std::clamp(choice[i].level, 0, 3);
        for (const std::string& path :
             {engine_bank_path(game_dir, family, level), exhaust_bank_path(game_dir, family, level)}) {
            auto found = loaded.find(path);
            if (found == loaded.end()) found = loaded.emplace(path, load_bank(path)).first;
            if (!found->second) continue;
            const size_t voices = found->second->patch->voice_count();
            car.banks.push_back(
                {found->second, PatchState(found->second->patch), std::vector<std::shared_ptr<Voice>>(voices)});
        }
        cars_.push_back(std::move(car));
    }
    if (choice.empty()) return;
    const auto own =
        loaded.find(exhaust_bank_path(game_dir, std::clamp(choice[0].family, 0, 3), std::clamp(choice[0].level, 0, 3)));
    if (own != loaded.end() && own->second)
        reflection_.exhaust.push_back({own->second, PatchState(own->second->patch),
                                       std::vector<std::shared_ptr<Voice>>(own->second->patch->voice_count())});
}

EngineSounds::~EngineSounds() {
    for (Car& car : cars_)
        for (Playing& p : car.banks) end(p);
    for (Playing& p : reflection_.exhaust) end(p);
}

void EngineSounds::end(Playing& p) {
    for (std::shared_ptr<Voice>& v : p.loops) {
        if (v) v->stop();
        v.reset();
    }
}

void EngineSounds::play(Playing& p, float gain, float pan) {
    const std::vector<PatchVoice>& voices = p.state.voices();
    for (size_t i = 0; i < voices.size(); ++i) {
        const PatchVoice& want = voices[i];
        std::shared_ptr<Voice>& loop = p.loops[i];
        if (!want.on) {
            if (loop) loop->stop();
            loop.reset();
            continue;
        }
        const float volume = gain * kEngineLevel * float(want.volume) / float(kFullVolume);
        if (!loop) {
            const size_t slot = size_t(want.slot);
            if (slot >= p.bank->samples.size() || !p.bank->samples[slot]) continue;
            loop = mixer_.play(std::make_unique<SampleSource>(p.bank->samples[slot], true), volume, SoundGroup::Engine);
        }
        loop->set_volume(volume);
        loop->set_pan(pan);
        loop->set_pitch(float(want.pitch) / float(kPatchPitchUnit));
    }
}

EngineSounds::Heard EngineSounds::hear_player(const Car& car, const EngineFrame& frame) {
    Heard heard;
    heard.view_angle = car.info.hood_view_angle;
    if (frame.view == EngineView::Hood) return heard;
    // How far the camera has turned from behind the car to its front (0x52e8c0, 0x52c140).
    const Vec3 forward = frame.cars[0].forward;
    const Vec3 way = frame.cars[0].position - frame.ear;
    const float lengths = std::hypot(way.x, way.y) * std::hypot(forward.x, forward.y);
    const float cosine = lengths > 0.01f ? (way.x * forward.x + way.y * forward.y) / lengths : 1.0f;
    const float turn = std::acos(std::clamp(cosine, -1.0f, 1.0f));
    heard.view_angle = car.info.view_angle + whole(turn / kPi * float(kAngles));
    return heard;
}

EngineSounds::Heard EngineSounds::hear_opponent(Car& car, const EngineCarState& state, const EngineFrame& frame,
                                                float dt) {
    Heard heard;
    heard.view_angle = car.info.view_angle;
    const float apart = size(state.position - frame.cars[0].position);
    if (car.distance >= 0 && dt > 0) heard.doppler = engine_doppler((apart - car.distance) / dt);
    car.distance = apart;
    // From the view direction, positive to the left.
    const float angle = heard_angle(frame.ear, frame.look, state.position);
    heard.volume = state.audible ? engine_distance_volume(size(state.position - frame.ear), angle) : 0.0f;
    heard.pan = -std::sin(angle) * kPanWidth;
    return heard;
}

void EngineSounds::set_params(Car& car, const Heard& heard) {
    const EngineTone& tone = car.sound.tone();
    const int rpm = std::clamp(whole(tone.rpm * 0.1024f), 0, 1024);
    const int load = std::clamp(whole(tone.load * 10.24f), 0, 1024);
    const int pitch = whole(float(car.info.pitch + kPitchRange) * heard.doppler) + car.detune - kPitchRange;
    for (Playing& p : car.banks) {
        p.state.set(PatchParam::EngineRpm, rpm);
        p.state.set(PatchParam::ExhaustRpm, rpm);
        p.state.set(PatchParam::EngineLoad, load);
        p.state.set(PatchParam::ExhaustLoad, load);
        p.state.set(PatchParam::EngineVolume, whole(float(tone.engine_volume) * heard.volume));
        p.state.set(PatchParam::ExhaustVolume, whole(float(tone.exhaust_volume) * heard.volume));
        p.state.set(PatchParam::Pitch, std::clamp(pitch, -kPitchRange, kPitchRange));
    }
}

void EngineSounds::update(const EngineFrame& frame, float dt) {
    if (frame.paused) {
        for (Car& car : cars_)
            for (Playing& p : car.banks) play(p, 0, 0);
        for (Playing& p : reflection_.exhaust) play(p, 0, 0);
        return;
    }
    rest_ += dt * 1000.0f;
    const int ticks = whole(rest_ / kTickMs + 0.001f);
    rest_ = (std::max)(0.0f, rest_ - float(ticks) * kTickMs);

    for (size_t i = 0; i < cars_.size() && i < frame.cars.size(); ++i) {
        Car& car = cars_[i];
        const EngineCarState& state = frame.cars[i];
        const Heard heard = i == 0 ? hear_player(car, frame) : hear_opponent(car, state, frame, dt);
        car.sound.update(state.drive, heard.view_angle, dt);
        set_params(car, heard);
        for (Playing& p : car.banks) {
            for (int t = 0; t < ticks; ++t) p.state.tick(kTickMs);
            play(p, 1, heard.pan);
        }
    }
    reflect(frame, ticks, dt);
}

// Tunnels, 0x52b2d0: the sound comes from behind, between the walls and nearer to the closer one.
void EngineSounds::reflect(const EngineFrame& frame, int ticks, float dt) {
    if (cars_.empty() || reflection_.exhaust.empty()) return;
    const Car& player = cars_.front();
    const EngineTone& tone = player.sound.tone();
    Reflection& r = reflection_;
    r.rpms[r.next] = tone.rpm;
    r.next = (r.next + 1) % r.rpms.size();
    Playing& p = r.exhaust.front();
    if (!frame.tunnel.inside) {
        if (r.on) end(p);
        r.on = false;
        return;
    }
    if (!r.on) r.fade.start(0, 1, kReflectionFadeMs);
    r.on = true;
    const float fade_in = r.fade.step(dt);
    const float rpm = (r.rpms[0] + r.rpms[1] + r.rpms[2]) / static_cast<float>(r.rpms.size());
    const int volume = frame.view == EngineView::Hood ? tone.engine_volume : tone.exhaust_volume;
    p.state.set(PatchParam::ExhaustRpm, std::clamp(whole(rpm * 0.1024f), 0, 1024));
    p.state.set(PatchParam::ExhaustLoad, kReflectionLoad);
    p.state.set(PatchParam::ExhaustVolume, whole(static_cast<float>(volume) * fade_in));
    p.state.set(PatchParam::Pitch, std::clamp(player.info.pitch + kReflectionPitch, -kPitchRange, kPitchRange));
    for (int t = 0; t < ticks; ++t) p.state.tick(kTickMs);
    play(p, 1, std::sin((2 * frame.tunnel.left_share - 1) * kHalfPi) * kPanWidth);
}

}  // namespace nfsu::audio
