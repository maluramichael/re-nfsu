#pragma once
// The sound of the engines: what the car does (engine speed, load, gear) becomes the parameters of the two patches of
// its banks (sound_patch.h), engine and exhaust, with four looped voices each. Rules of Speed.exe 1.4, addresses in
// docs/module-audio.md "Engine sound". EngineSound is the logic of one car without files or a device, EngineSounds
// plays all cars of a race on the mixer.
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "audio/mixer.h"
#include "audio/sound_patch.h"
#include "audio/tunnel.h"
#include "core/math.h"

namespace nfsu::audio {

// State of the car in this frame.
struct EngineDrive {
    float rpm = 0;       // 0..10000, share of the highest engine speed
    float torque = 0;    // 0..100, share of the largest torque
    float throttle = 0;  // 0..1
    int gear = 1;        // 0 reverse, 1 neutral, 2 first gear ...
    float ratio = 1;     // of the gear, without sign
};

// What goes into the patches.
struct EngineTone {
    float rpm = 0;           // 0..10000
    float load = 0;          // 0..100
    int engine_volume = 0;   // 0..0x7fff
    int exhaust_volume = 0;  // 0..0x7fff
};

// A value that moves over time (Speed.exe 1.4 0x5326f0).
class Glide {
public:
    enum class Shape { Linear, SlowStart, SlowEnd };
    void start(float from, float to, float ms, Shape shape = Shape::Linear);
    void aim(float to) { to_ = to; }
    float step(float dt);
    float value() const { return value_; }
    bool done() const { return done_; }

private:
    float from_ = 0, to_ = 0, seconds_ = 0.01f, time_ = 0, value_ = 0;
    Shape shape_ = Shape::Linear;
    bool done_ = true;
};

class EngineSound {
public:
    EngineSound(const EngineSoundInfo& info, bool opponent) : info_(info), opponent_(opponent) {}

    // Moves on by dt in steps of 1/60 s. view_angle: 0 the exhaust side faces the listener .. 1024 the engine side.
    void update(const EngineDrive& in, int view_angle, float dt);
    const EngineTone& tone() const { return tone_; }
    // Volumes for both patches out of the build-up at high speed, 0..1.
    float surge() const { return surge_.value(); }

private:
    enum class Shift { None, UpDrop, UpJoin, DownDrop, DownBlip, DownFall, DownJoin };
    enum class Surge { Start, Rising, Held, Falling, Shifting };

    void step(const EngineDrive& in, int view_angle);
    void gear_changed(int gear);
    void advance_shift(const EngineDrive& in);
    void follow_throttle(float throttle);
    void update_load(const EngineDrive& in);
    void update_surge(const EngineDrive& in);
    void raise_surge(float from, const EngineDrive& in);
    void update_volume(int view_angle);
    void fill_load(float value);
    bool high_speed(int gear) const;

    EngineSoundInfo info_;
    bool opponent_;
    EngineTone tone_;
    float rest_ = 0;  // time not yet stepped
    bool first_ = true;
    int gear_ = 1;
    Shift shift_ = Shift::None;
    Glide rpm_, load_, push_;
    std::array<float, 10> loads_{};  // the last ten frames
    size_t load_count_ = 0, load_next_ = 0;
    bool on_throttle_ = false;
    int throttle_frames_ = 0;  // since the throttle was opened or closed; opponents: how long it wants to change
    Surge surge_state_ = Surge::Start;
    Glide surge_;
};

// Loudness of a sound at a distance, with a reach that depends on the direction it comes from (0x52e380, preset
// 0x6f4260 of the opponents). angle: radians from the view direction. 0..1.
float engine_distance_volume(float meters, float angle);
// Pitch factor for a car that moves away from the player's with speed m/s (0x52f030).
float engine_doppler(float speed);

// One car of the race: which bank it would like and its record.
struct EngineCar {
    int family = 0;  // engine_family_for_car
    int level = 0;   // engine upgrade 0..3
    EngineSoundInfo info;
};
struct EngineBankChoice {
    int family = 0;
    int level = 0;
};
// The original has room for the bank of the player and one more (0x51dec0); an opponent whose engine is neither of
// them takes turns with the two (0x523e00). One entry per car, cars[0] is the player.
std::vector<EngineBankChoice> choose_engine_banks(const std::vector<EngineCar>& cars);

struct EngineCarState {
    EngineDrive drive;
    Vec3 position;
    Vec3 forward{1, 0, 0};
    bool audible = true;
};
enum class EngineView { Outside, Hood };
// All cars of a frame in the order of EngineSounds.
struct EngineFrame {
    std::vector<EngineCarState> cars;
    Vec3 ear;            // camera
    Vec3 look{1, 0, 0};  // its direction
    EngineView view = EngineView::Outside;
    TunnelPlace tunnel;  // of the player's car
    bool paused = false;
};

class EngineSounds {
public:
    // mixer has to outlive this. A bank that cannot be read leaves its cars silent (one line in the log).
    EngineSounds(Mixer& mixer, const std::string& game_dir, const std::vector<EngineCar>& cars);
    ~EngineSounds();
    EngineSounds(const EngineSounds&) = delete;
    EngineSounds& operator=(const EngineSounds&) = delete;
    EngineSounds(EngineSounds&&) = delete;
    EngineSounds& operator=(EngineSounds&&) = delete;

    void update(const EngineFrame& frame, float dt);
    const EngineSound& car(size_t i) const { return cars_.at(i).sound; }
    // The walls of a tunnel throw the player's exhaust back.
    bool reflecting() const { return reflection_.on; }

private:
    struct Bank {
        std::shared_ptr<const SoundPatch> patch;
        std::vector<std::shared_ptr<const PcmSound>> samples;  // index = place in the bank
    };
    struct Playing {
        std::shared_ptr<const Bank> bank;
        PatchState state;
        std::vector<std::shared_ptr<Voice>> loops;  // one per voice of the patch, empty = off
    };
    struct Car {
        EngineSound sound;
        EngineSoundInfo info;
        int detune = 0;
        std::vector<Playing> banks;  // engine and exhaust
        float distance = -1;         // to the player's car in the last frame
    };

    // The exhaust of the player a second time, from the walls of a tunnel (0x52b500, 0x52bc50).
    struct Reflection {
        std::vector<Playing> exhaust;  // one, or none without its bank
        Glide fade;
        std::array<float, 3> rpms{};  // the last three frames
        size_t next = 0;
        bool on = false;
    };

    // How a car reaches the ear.
    struct Heard {
        float volume = 1;
        float pan = 0;
        float doppler = 1;
        int view_angle = 0;
    };

    static std::shared_ptr<const Bank> load_bank(const std::string& path);
    static Heard hear_player(const Car& car, const EngineFrame& frame);
    static Heard hear_opponent(Car& car, const EngineCarState& state, const EngineFrame& frame, float dt);
    static void set_params(Car& car, const Heard& heard);
    void play(Playing& p, float gain, float pan);
    void reflect(const EngineFrame& frame, int ticks, float dt);
    static void end(Playing& p);

    Mixer& mixer_;
    std::vector<Car> cars_;
    Reflection reflection_;
    float rest_ = 0;  // time until the next tick of the patches
};

}  // namespace nfsu::audio
