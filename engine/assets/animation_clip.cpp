#include "assets/animation_clip.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

#include "assets/clip_codecs.h"
#include "assets/eagl_object.h"
#include "core/hash.h"

namespace nfsu {
namespace {

constexpr uint32_t kBankChunk = 0xe34010;
constexpr uint16_t kCombination = 15;

std::string string_at(ByteView data, size_t offset) {
    if (offset > data.size) throw std::out_of_range("name outside of the bank");
    return data.read_string(offset, data.size - offset);
}

// Clip type 15: +8 number of parts, +0xa frames, +0xc the parts. All parts write into the same pose, the last one
// first. Nothing for a clip with a part of another kind.
std::optional<AnimationClip> read_combination(ByteView data, size_t at) {
    AnimationClip clip;
    const size_t parts = data.read<uint16_t>(at + 8);
    clip.frames = data.read<uint16_t>(at + 0x0a);
    for (size_t i = parts; i-- > 0;) {
        const size_t part = data.read<uint32_t>(at + 0x0c + i * 4);
        if (!clip_codec::append_tracks(data, part, clip.tracks)) return std::nullopt;
    }
    return clip;
}

// A clip that is one packing alone has as many frames as its longest track has keys.
std::optional<AnimationClip> read_single(ByteView data, size_t at) {
    AnimationClip clip;
    if (!clip_codec::append_tracks(data, at, clip.tracks)) return std::nullopt;
    for (const ClipTrack& track : clip.tracks) clip.frames = std::max(clip.frames, uint32_t(track.key_count()));
    return clip;
}

// Calls use(data, place of the clip, name) for every clip of a bank.
// Bank: +4 number of clips, +0xc list of the clips, +0x10 list of their names.
template <typename Use>
void walk_bank(const EaglObject& object, const std::string& file, const Use& use) {
    const EaglObject::Symbol* bank = object.find("__AnimationBank:::");
    if (!bank) throw std::runtime_error(file + ": animation bank without its symbol");
    const ByteView data = object.data();
    const size_t count = data.read<uint32_t>(size_t(bank->value) + 4);
    const size_t clips = data.read<uint32_t>(size_t(bank->value) + 0x0c);
    const size_t names = data.read<uint32_t>(size_t(bank->value) + 0x10);
    for (size_t i = 0; i < count; ++i) {
        use(data, data.read<uint32_t>(clips + i * 4), string_at(data, data.read<uint32_t>(names + i * 4)));
    }
}

template <typename Use>
void walk_banks(const ChunkFile& file, const Use& use) {
    file.walk([&](const Chunk& c, int) {
        if (c.id != kBankChunk) return;
        walk_bank(EaglObject(c.aligned_payload(file.bytes(), 0x10), file.name()), file.name(), use);
    });
}

void set_name(AnimationClip& clip, const std::string& name) {
    clip.name = name;
    clip.name_hash = string_hash(name);
}

}  // namespace

void AnimationClip::sample(double frame, Pose& pose) const {
    const double time = std::max(frame, 0.0);
    for (const ClipTrack& track : tracks) {
        const size_t last = track.key_count() - 1;
        if (size_t(track.channel) + track.width > pose.size()) continue;
        const size_t key = std::min(size_t(time), last), next = std::min(key + 1, last);
        const float share = next == key ? 0.0f : float(time - double(key));
        const float* a = &track.keys[key * track.width];
        const float* b = &track.keys[next * track.width];
        float* out = &pose[track.channel];
        float square = 0;
        for (size_t i = 0; i < track.width; ++i) {
            out[i] = a[i] + (b[i] - a[i]) * share;
            square += out[i] * out[i];
        }
        // 0x631410 does this for packing 17. Packing 11 leaves it out (0x629f40), the difference is below what is seen.
        if (track.width == 4 && square > 0)
            for (size_t i = 0; i < 4; ++i) out[i] /= std::sqrt(square);
    }
}

std::vector<AnimationClip> load_animation_clips(const ChunkFile& file) {
    std::vector<AnimationClip> out;
    walk_banks(file, [&](ByteView data, size_t at, const std::string& name) {
        if (data.read<uint16_t>(at) != kCombination) return;
        std::optional<AnimationClip> clip = read_combination(data, at);
        if (!clip) return;
        set_name(*clip, name);
        out.push_back(std::move(*clip));
    });
    return out;
}

std::optional<AnimationClip> load_animation_clip(const ChunkFile& file, uint32_t name_hash) {
    std::optional<AnimationClip> out;
    walk_banks(file, [&](ByteView data, size_t at, const std::string& name) {
        if (out || string_hash(name) != name_hash) return;
        out = data.read<uint16_t>(at) == kCombination ? read_combination(data, at) : read_single(data, at);
        if (out) set_name(*out, name);
    });
    return out;
}

}  // namespace nfsu
