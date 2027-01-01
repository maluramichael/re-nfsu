#pragma once
// The mixing rules of a sound bank: every .abk carries a small x86 program ("patch") that calls one node function of
// Speed.exe after the other and copies the results from node to node. Here that program is never executed: the few
// instructions it is made of are read as a wiring list, the constants and curves come from the file of the player,
// and our own code evaluates the nodes. Format, node numbers and addresses: docs/module-audio/driving.md "The mixing rules in
// the bank".
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "audio/sound_random.h"

namespace nfsu::audio {

// Parameters of the engine patches (CAR class: ENG and EXH banks), index in the parameter node.
enum class PatchParam : uint8_t {
    Family = 1,
    Level = 2,
    EngineRpm = 4,   // 0..1024
    ExhaustRpm = 5,  // 0..1024
    EngineLoad = 6,  // 0 coasting .. 1024 full load
    ExhaustLoad = 7,
    EngineVolume = 8,  // 0..0x7fff
    ExhaustVolume = 9,
    Azimuth = 17,  // 0..0x10000
    Pitch = 18,    // -0x3fff..0x3fff
};

// Parameters of the wind (class FX_WIND: WIND_00 and WIND_01).
enum class WindParam : uint8_t {
    LeftVolume = 1,    // 0..0x7fff
    LeftAzimuth = 3,   // 0..0xffff, a full turn
    RightVolume = 4,   // 0..0x7fff
    RightAzimuth = 5,  // 0..0xffff
    Speed = 6,         // 0..1040
};

// Parameters of a hit (classes IMPACT_WORLD and IMPACT_SMOKABLE) and of the scraping (SCRAPE_WORLD).
enum class ImpactParam : uint8_t {
    Volume = 0,    // 0..0x7fff
    Pitch = 1,     // 0x1000 = as recorded
    Azimuth = 2,   // 0..0xffff
    Sample = 3,    // index in the samples of the class, from 0
    Strength = 4,  // 0..127
};

// Parameters of the tyres of one side (class FX_SKID: SKID_PAV and SKIDS_DRIFT, each also with a 2). The rest are
// pitches that the game leaves at 0x1000.
enum class SkidParam : uint8_t {
    VolumeA = 0,  // 0..0x7fff, of three groups of voices
    VolumeB = 1,
    VolumeC = 2,
    Spin = 3,     // 0..1024
    Slide = 4,    // 0..1024
    Brake = 5,    // 0..1023
    Azimuth = 6,  // 0..0xffff
    Drift = 7,    // 0 in the banks SKID_PAV, 1 in SKIDS_DRIFT
    PitchA = 8,   // 0x1000 = as recorded
    PitchB = 9,
    PitchC = 10,
    Angle = 11,  // between the car and its way, 0..180 degrees
    Speed = 12,  // 0..1000 mph
};

// Parameters of the turbo (class FX_TURBO_01: the banks TURBO_*), 0x525aa0.
enum class TurboParam : uint8_t {
    Kind = 0,        // 0 whistle, 1 blow-off, from 2 on a hard one
    Volume = 1,      // 0..0x7fff
    Pressure = 2,    // 0..0x2000, 1024 = full
    Azimuth = 3,     // 0..0xffff
    EngineSide = 4,  // 0..1024, see engine_side in hearing.h
    EngineRpm = 5,   // 0..10000
};

// Parameters of the road under one side (class FX_ROADNOISE: ROADNOISE_00).
enum class RoadParam : uint8_t {
    Sample = 0,   // index in the samples of the program, 0..15
    Volume = 1,   // 0..0x7fff
    Pitch = 2,    // 0..0x1fff, 0x1000 = as recorded
    Azimuth = 3,  // 0..0xffff
    Mode = 4,     // 0 a loop, 1 a single sound
    Dirt = 5,     // 1 on a dirt road
};

// What one voice node wants from the mixer.
struct PatchVoice {
    bool on = false;
    bool once = false;  // its sample has no loop: the voice goes off at the end of it
    int slot = 0;       // place in the bank, from 1
    int volume = 0;     // 0..0x7fff
    int pitch = 0;      // 0x1000 = as recorded
    int azimuth = 0;    // 0..0xffff, a full turn
};
constexpr int kPatchPitchUnit = 0x1000;
constexpr int kPatchFullVolume = 0x7fff;
constexpr float kPatchTickMs = 10;  // step of the sound server of the original, 0x651edf

class SoundPatch {
public:
    // Reads module and wiring. A module can hold several programs, each for a class of sounds; without a class the
    // first one is taken. Several programs can listen to the same class: nth counts them from 0. Throws
    // std::runtime_error if there is no such program or it contains anything else than the known instructions and
    // nodes.
    static std::shared_ptr<const SoundPatch> load(const std::string& path, std::string_view sound_class = {},
                                                  size_t nth = 0);
    static std::shared_ptr<const SoundPatch> parse(std::vector<uint8_t> file, const std::string& name,
                                                   std::string_view sound_class = {}, size_t nth = 0);

    size_t voice_count() const { return voices_.size(); }

private:
    friend class PatchState;
    enum class Node : uint8_t {
        Released,
        End,
        Params,
        Counter,
        Random,
        Shuffle,
        Trigger,
        Timer,
        Latch,
        AnyOf,
        Delay,
        Curve,
        Product,
        ProductOfMany,
        Sum,
        Difference,
        Select,
        Quotient,
        Wave,
        Ramp,
        CappedSum,
        Voice,
    };
    // One step: a node call (its state at offset at), a copy between cells or the end of a flag that holds for one run.
    // Maximum and Minimum compare with the value of LoadSecond.
    enum class Step : uint8_t { Call, Load, LoadSecond, Add, Multiply, Maximum, Minimum, Store, ClearFlag };
    struct Op {
        Step step = Step::Call;
        Node node = Node::Params;  // only for a call
        uint32_t at = 0;
    };

    struct ProgramReader;

    // Cells of a fresh instance: size bytes from start on.
    void read_template(uint32_t start, uint32_t size);
    void check_node(const Op& op) const;
    void check_shuffle(uint32_t at) const;
    void check_delay(uint32_t at) const;

    std::vector<uint8_t> header_;  // code module with constants and curves
    std::vector<Op> ops_;
    std::vector<int32_t> initial_;      // cells of a fresh instance, one per 4 bytes
    std::vector<uint32_t> curves_;      // offset of every curve node
    std::vector<uint32_t> voices_;      // offset of every voice node
    std::vector<float> lengths_;        // ms of the sample at each place that has no loop, else 0
    std::optional<uint32_t> released_;  // offset of the node that hears of the release
    uint32_t params_ = 0;               // offset of the parameter values
};

// A running instance of a patch.
class PatchState {
public:
    explicit PatchState(std::shared_ptr<const SoundPatch> patch, uint32_t seed = 1);

    template <class Param>
    void set(Param param, int value) {
        cell(patch_->params_ + 4 * static_cast<uint32_t>(param)) = value;
    }
    // Evaluates all nodes once; ramps and waves move by ms.
    void tick(float ms);
    // As many ticks of the sound server as fit in dt seconds, the rest is kept.
    void advance(float dt);
    // In the order of the program.
    const std::vector<PatchVoice>& voices() const { return voices_; }
    // The game lets go of the sound: the program fades it out and ends, or ends when its samples are over.
    void release();
    // The program is over: the original drops the sound then, here its owner has to. The engine banks say so whenever
    // the parameters Family and Level are not theirs.
    bool ended() const { return ended_; }

private:
    // What a voice node remembers of its sample.
    struct Playback {
        bool over = false;  // played to its end, only off arms it again
        bool sounding = false;
        double at_ms = 0;
    };

    int32_t call(const SoundPatch::Op& op, float ms);
    int32_t counter(uint32_t at);
    int32_t random(uint32_t at);
    int32_t shuffle(uint32_t at);
    // One of the values a shuffle deals, packed as bytes or as words of 16 bits.
    int32_t card(uint32_t shuffle, uint32_t index) const;
    void set_card(uint32_t shuffle, uint32_t index, int32_t value);
    int32_t trigger(uint32_t at);
    int32_t timer(uint32_t at, float ms);
    int32_t latch(uint32_t at);
    int32_t any_of(uint32_t at) const;
    int32_t delay(uint32_t at, float ms);
    int32_t product_of_many(uint32_t at) const;
    int32_t sum(uint32_t at, uint32_t inputs) const;
    int32_t wave(uint32_t at, float ms);
    int32_t curve(uint32_t at) const;
    int32_t ramp(uint32_t at, float ms);
    int32_t voice(uint32_t at, float ms);
    void choose_sample(uint32_t at, PatchVoice& v) const;
    // Checked: where a node lies comes from the file.
    int32_t& cell(uint32_t at) { return cells_.at(at / 4); }
    int32_t cell(uint32_t at) const { return cells_.at(at / 4); }
    float real(uint32_t at) const;
    void set_real(uint32_t at, float v);

    std::shared_ptr<const SoundPatch> patch_;
    std::vector<int32_t> cells_;
    std::vector<PatchVoice> voices_;
    std::vector<Playback> playbacks_;  // as voices_
    bool ended_ = false;
    SoundRandom random_;
    float rest_ = 0;  // ms not ticked yet
};

}  // namespace nfsu::audio
