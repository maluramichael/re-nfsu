#pragma once
// The mixing rules of a sound bank: every .abk carries a small x86 program ("patch") that calls one node function of
// Speed.exe after the other and copies the results from node to node. Here that program is never executed: the few
// instructions it is made of are read as a wiring list, the constants and curves come from the file of the player,
// and our own code evaluates the nodes. Format, node numbers and addresses: docs/module-audio.md "Engine sound".
#include <array>
#include <cstdint>
#include <memory>
#include <string>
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

// Parameters of the patches of IMPACT_MB.abk.
enum class ImpactParam : uint8_t {
    Volume = 0,    // 0..0x7fff
    Pitch = 1,     // kPatchPitchUnit = as recorded
    Sample = 3,    // index in the sample list of the class
    Strength = 4,  // 0..127
};

// What one voice node wants from the mixer.
struct PatchVoice {
    bool on = false;
    int slot = 0;    // place in the bank, from 1
    int volume = 0;  // 0..0x7fff
    int pitch = 0;   // 0x1000 = as recorded
};
constexpr int kPatchPitchUnit = 0x1000;

class SoundPatch {
public:
    // Reads module and wiring. Throws std::runtime_error for a program that contains anything else than the known
    // instructions and nodes.
    static std::shared_ptr<const SoundPatch> load(const std::string& path);
    static std::shared_ptr<const SoundPatch> parse(std::vector<uint8_t> file, const std::string& name);

    size_t voice_count() const { return voices_.size(); }

private:
    friend class PatchState;
    enum class Node : uint8_t {
        Ignored,  // family gates, end of the patch, vibrato (0 in every bank)
        Params,
        Curve,
        Product,
        Difference,
        Select,
        Quotient,
        Ramp,
        StartFlag,
        Random,
        Sum,
        Voice,
    };
    // One step: a node call (its state at offset at), a copy between cells, or the lowest byte of a cell set to 0.
    enum class Step : uint8_t { Call, Load, Add, Store, Clear };
    struct Op {
        Step step = Step::Call;
        Node node = Node::Ignored;
        uint32_t at = 0;
    };

    struct ProgramReader;

    // pointers: offsets of all cells that hold an address in the module. size: bytes of an instance.
    void read_template(const std::vector<uint32_t>& pointers, uint32_t size);

    std::vector<uint8_t> header_;  // code module with constants and curves
    std::vector<Op> ops_;
    std::vector<int32_t> initial_;  // cells of a fresh instance, one per 4 bytes
    std::vector<uint32_t> curves_;  // offset of every curve node
    std::vector<uint32_t> voices_;  // offset of every voice node
    uint32_t params_ = 0;           // offset of the parameter values
};

// A running instance of a patch.
class PatchState {
public:
    // seed: of the random nodes.
    explicit PatchState(std::shared_ptr<const SoundPatch> patch, uint32_t seed = 1);

    void set(PatchParam param, int value) { set_param(static_cast<uint32_t>(param), value); }
    void set(ImpactParam param, int value) { set_param(static_cast<uint32_t>(param), value); }
    // Evaluates all nodes once; the ramps move by ms (the sound server of the original ticks every 10 ms, 0x651edf).
    void tick(float ms);
    // In the order of the program.
    const std::vector<PatchVoice>& voices() const { return voices_; }

private:
    void set_param(uint32_t index, int value);
    int32_t call(const SoundPatch::Op& op, float ms);
    int32_t random(uint32_t at);
    int32_t sum(uint32_t at) const;
    int32_t curve(uint32_t at) const;
    int32_t ramp(uint32_t at, float ms);
    int32_t voice(uint32_t at);
    // Checked: where a node lies comes from the file.
    int32_t& cell(uint32_t at) { return cells_.at(at / 4); }
    int32_t cell(uint32_t at) const { return cells_.at(at / 4); }
    float real(uint32_t at) const;
    void set_real(uint32_t at, float v);

    std::shared_ptr<const SoundPatch> patch_;
    std::vector<int32_t> cells_;
    std::vector<PatchVoice> voices_;
    SoundRandom random_;
};

}  // namespace nfsu::audio
