#pragma once
// The recordings of STRM_SpecialStream_MB: the player's engine blows up or their car is totaled in a drag race, and the
// freight train of track 1201 and the plane of 1004. Speed.exe 1.4: when 0x5381b0, which voice 0x538090. docs/module-audio.md, "Special
// streams".
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

#include "audio/mixer.h"
#include "audio/sound_commands.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

// The groups of the bank that are played here, by their number in it.
enum class SpecialGroup : uint8_t { EngineBlown = 0, Totaled = 1, Train = 3, Plane = 4 };

// One race.
class SpecialStreams {
public:
    struct Playing {
        SpecialGroup group = SpecialGroup::EngineBlown;
        size_t stream = 0;  // in the bank
        std::shared_ptr<Voice> voice;
    };
    using Voices = std::array<std::optional<Playing>, 2>;

    // streams: the bank, null keeps all silent. mixer has to outlive this.
    SpecialStreams(Mixer& mixer, std::shared_ptr<StreamBank> streams, uint32_t seed);
    ~SpecialStreams();
    SpecialStreams(const SpecialStreams&) = delete;
    SpecialStreams& operator=(const SpecialStreams&) = delete;
    SpecialStreams(SpecialStreams&&) = delete;
    SpecialStreams& operator=(SpecialStreams&&) = delete;

    void update(const RaceSoundInput& in);
    const Voices& voices() const { return voices_; }

private:
    void start_train(const RaceSoundInput& in);
    void start_plane(const RaceSoundInput& in);
    void start_wrecks(const RaceSoundInput& in);
    bool plays(SpecialGroup group) const;
    void play(SpecialGroup group);
    void steer(const RaceSoundInput& in);

    Mixer& mixer_;
    std::shared_ptr<StreamBank> streams_;
    UnheardPicker picker_;
    Voices voices_;
    bool train_played_ = false;
    bool plane_played_ = false;  // since it came into reach
    std::array<DragWreck, kSoundPlayers> played_{};
};

}  // namespace nfsu::audio
