#pragma once
// The sound of the freight train of track 1201. Speed.exe 1.4: start 0x538235, placed at the train with the reach
// 0x6f46c0 (0x53d4b3). docs/module-train.md, "Sound".
#include <memory>

#include "audio/mixer.h"
#include "audio/sound_commands.h"

namespace nfsu::audio {

class TrainSound {
public:
    // streams: STRM_SpecialStream_MB. mixer has to outlive this.
    TrainSound(Mixer& mixer, std::shared_ptr<StreamBank> streams);
    ~TrainSound();
    TrainSound(const TrainSound&) = delete;
    TrainSound& operator=(const TrainSound&) = delete;
    TrainSound(TrainSound&&) = delete;
    TrainSound& operator=(TrainSound&&) = delete;

    void update(const RaceSoundInput& in);
    bool started() const { return voice_ != nullptr; }

private:
    Mixer& mixer_;
    std::shared_ptr<StreamBank> streams_;
    std::shared_ptr<Voice> voice_;  // plays once per race
};

}  // namespace nfsu::audio
