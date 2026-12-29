#pragma once
// Clips of the people, cars and cameras of a scene (crowd_male_standtalk_s, ZPM_Car1_t): animation banks, chunk
// 0xe34010 in Tracks/STREAM*.BUN, loaded by AnimBank_DynamicLoad 0x47af20 (Speed.exe 1.4). The packed keys are
// described in docs/module-crowd.md.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/skeleton.h"

namespace nfsu {

// The keys of 1, 3 or 4 neighbouring channels of a pose, one key per frame. A channel that stands still has one key.
struct ClipTrack {
    uint16_t channel = 0;  // first one, see pose_channel
    uint8_t width = 0;     // 4 = a rotation
    std::vector<float> keys;

    size_t key_count() const { return keys.size() / width; }
};

struct AnimationClip {
    std::string name;
    uint32_t name_hash = 0;
    uint32_t frames = 0;
    std::vector<ClipTrack> tracks;

    // Writes the channels of the clip at this frame, between two frames blended in a straight line. Outside of the
    // clip its first or last frame. Channels the pose does not have are left out.
    void sample(double frame, Pose& pose) const;
};

// Every combination (type 15) of the packings 10, 11, 17, 20 and 21, all that the start scenes use. Clips with other
// parts are left out. Throws on broken data.
std::vector<AnimationClip> load_animation_clips(const ChunkFile& file);

// One clip by the string_hash of its name, also one that is a single packing and no combination (the way of the train).
// Nothing if the file has no such clip or it uses another packing.
[[nodiscard]] std::optional<AnimationClip> load_animation_clip(const ChunkFile& file, uint32_t name_hash);

}  // namespace nfsu
