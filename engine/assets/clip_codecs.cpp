#include "assets/clip_codecs.h"

#include <array>
#include <cmath>
#include <stdexcept>

#include "assets/animation_clip.h"

namespace nfsu::clip_codec {
namespace {

constexpr uint16_t kDeltaScalars = 10;
constexpr uint16_t kDeltaRotations = 11;  // 0x629f40
constexpr uint16_t kRotations = 17;       // 0x6315f0
constexpr uint16_t kVectors = 20;         // 0x62df90
constexpr uint16_t kScalars = 21;         // 0x62cb50

float unit(uint16_t v) {
    return float(v) / 65535.0f;
}
float unit(uint8_t v) {
    return float(v) / 255.0f;
}

// Packings 17, 20 and 21 cut the keys into blocks of 1 << shift: one key with 16 bits per component, then the others
// with 8 bits as step from the key before. The steps add up (0x63185d, 0x62e257, 0x62cb50 for packing 21). The rest
// that fills no block follows in the same way.
struct Blocks {
    ByteView bytes;  // from the first block on
    size_t keys = 0;
    size_t shift = 0;
    size_t row = 0;  // components of all tracks: bytes of a row of steps

    size_t stride() const { return align_up(((size_t(1) << shift) + 1) * row, 2); }
    size_t in_block(size_t key) const { return key & ((size_t(1) << shift) - 1); }
    uint16_t base(size_t key, size_t component) const {
        return bytes.read<uint16_t>((key >> shift) * stride() + component * 2);
    }
    uint8_t step(size_t key, size_t component) const {
        return bytes.read<uint8_t>((key >> shift) * stride() + (in_block(key) + 1) * row + component);
    }
    size_t size() const {
        const size_t rest = in_block(keys);
        return (keys >> shift) * stride() + (rest ? (rest + 1) * row : 0);
    }
};

// Checks that the data hold all keys, before anything is allocated for them.
Blocks blocks_at(ByteView data, size_t at, Blocks blocks) {
    constexpr size_t kMaxShift = 8;
    if (blocks.shift > kMaxShift || blocks.keys == 0) throw std::runtime_error("animation clip with broken blocks");
    if (at > data.size) throw std::out_of_range("animation clip outside of its bank");
    blocks.bytes = data.sub(at, data.size - at);
    if (blocks.size() > blocks.bytes.size) throw std::out_of_range("animation clip longer than its bank");
    return blocks;
}

using Rotation = std::array<float, 4>;

// w is not stored, only its sign.
Rotation complete(float x, float y, float z, bool negative) {
    const float square = x * x + y * y + z * z;
    if (square > 1) {
        const float length = std::sqrt(square);
        return {x / length, y / length, z / length, 0};
    }
    const float w = std::sqrt(1 - square);
    return {x, y, z, negative ? -w : w};
}

// 0x631280: the lowest bit of x is the sign of w.
Rotation unpack_rotation(uint16_t x, uint16_t y, uint16_t z) {
    return complete(float(x >> 1) * 2 / 32767.0f - 1, unit(y) * 2 - 1, unit(z) * 2 - 1, (x & 1) != 0);
}

ClipTrack rotation_track(uint8_t bone) {
    return {uint16_t(bone * pose_channel::kPerBone + pose_channel::kRotation), 4, {}};
}

// Packing 17: +4 keys, +6 moving bones, +7 still bones, +0xc list of the moving bones, +0x10 shift, +0x12 per moving
// bone offset and scale of the steps, then the blocks, the list of the still bones and their keys.
void append_rotations(ByteView data, size_t at, std::vector<ClipTrack>& tracks) {
    const size_t keys = data.read<uint16_t>(at + 4), moving = data.read<uint8_t>(at + 6),
                 still = data.read<uint8_t>(at + 7);
    if (data.read<uint32_t>(at + 8) != 0) throw std::runtime_error("animation clip with a list of key times");
    const size_t bones = data.read<uint32_t>(at + 0x0c), ranges = at + 0x12;
    const Blocks blocks = blocks_at(data, ranges + moving * 12, {{}, keys, data.read<uint8_t>(at + 0x10), moving * 3});
    for (size_t t = 0; t < moving; ++t) {
        float offset[3], scale[3];
        for (size_t i = 0; i < 3; ++i) {
            offset[i] = unit(data.read<uint16_t>(ranges + t * 12 + i * 2)) * 2 - 1;
            scale[i] = unit(data.read<uint16_t>(ranges + t * 12 + 6 + i * 2)) * 2;
        }
        ClipTrack track = rotation_track(data.read<uint8_t>(bones + t));
        Rotation q{};
        for (size_t k = 0; k < keys; ++k) {
            const size_t c = t * 3;
            if (blocks.in_block(k) == 0) {
                q = unpack_rotation(blocks.base(k, c), blocks.base(k, c + 1), blocks.base(k, c + 2));
            } else {
                const uint8_t x = blocks.step(k, c);
                q = complete(q[0] + float(x >> 1) / 127.0f * scale[0] + offset[0],
                             q[1] + unit(blocks.step(k, c + 1)) * scale[1] + offset[1],
                             q[2] + unit(blocks.step(k, c + 2)) * scale[2] + offset[2], (x & 1) != 0);
            }
            track.keys.insert(track.keys.end(), q.begin(), q.end());
        }
        tracks.push_back(std::move(track));
    }
    const size_t still_bones = ranges + moving * 12 + blocks.size();
    const size_t still_keys = align_up(still_bones + still, 2);
    for (size_t t = 0; t < still; ++t) {
        ClipTrack track = rotation_track(data.read<uint8_t>(still_bones + t));
        const size_t key = still_keys + t * 6;
        const Rotation q =
            unpack_rotation(data.read<uint16_t>(key), data.read<uint16_t>(key + 2), data.read<uint16_t>(key + 4));
        track.keys.assign(q.begin(), q.end());
        tracks.push_back(std::move(track));
    }
}

// Smallest value and range of one component, offset and scale of the steps in its blocks.
struct ValueRange {
    float low = 0, range = 0, offset = 0, scale = 0;

    // The value of a key, from the value of the key before it.
    float next(float before, const Blocks& blocks, size_t key, size_t component) const {
        if (blocks.in_block(key) == 0) return low + unit(blocks.base(key, component)) * range;
        return before + unit(blocks.step(key, component)) * scale + offset;
    }
};

ValueRange read_value_range(ByteView ranges, size_t width, size_t i) {
    ValueRange r;
    r.low = ranges.read<float>(i * 4);
    r.range = ranges.read<float>((width + i) * 4);
    r.offset = (unit(ranges.read<uint16_t>(width * 8 + i * 2)) * 2 - 1) * r.range;
    r.scale = unit(ranges.read<uint16_t>(width * 10 + i * 2)) * 2 * r.range;
    return r;
}

// Packings 20 (three components, translations) and 21 (one): +4 list of the moving channels, +0xc keys, +0xe moving,
// +0x10 shift, +0x11 still, +0x14 per moving track smallest value, range and the two factors of the steps, then
// the blocks, the list of the still channels and their values.
void append_values(ByteView data, size_t at, uint8_t width, std::vector<ClipTrack>& tracks) {
    if (data.read<uint32_t>(at + 8) != 0) throw std::runtime_error("animation clip with a list of key times");
    const size_t channels = data.read<uint32_t>(at + 4), keys = data.read<uint16_t>(at + 0x0c),
                 moving = data.read<uint16_t>(at + 0x0e), still = data.read<uint8_t>(at + 0x11);
    const size_t ranges = at + 0x14, range_size = size_t(width) * 12;
    const Blocks blocks =
        blocks_at(data, ranges + moving * range_size, {{}, keys, data.read<uint8_t>(at + 0x10), moving * width});
    for (size_t t = 0; t < moving; ++t) {
        const ByteView r = data.sub(ranges + t * range_size, range_size);
        ClipTrack track{data.read<uint16_t>(channels + t * 2), width, std::vector<float>(keys * width)};
        for (size_t i = 0; i < width; ++i) {
            const ValueRange range = read_value_range(r, width, i);
            float value = 0;
            for (size_t k = 0; k < keys; ++k) {
                value = range.next(value, blocks, k, t * width + i);
                track.keys[k * width + i] = value;
            }
        }
        tracks.push_back(std::move(track));
    }
    const size_t still_channels = align_up(ranges + moving * range_size + blocks.size(), 2);
    const size_t still_values = align_up(still_channels + still * 2, 4);
    for (size_t t = 0; t < still; ++t) {
        ClipTrack track{data.read<uint16_t>(still_channels + t * 2), width, {}};
        for (size_t i = 0; i < width; ++i) track.keys.push_back(data.read<float>(still_values + (t * width + i) * 4));
        tracks.push_back(std::move(track));
    }
}

// Packings 10 (single channels) and 11 (rotations): +4 the keys, +8 frames, +0xa first channel of each track. The keys:
// number of floats, bits, per float smallest step, unit of the step and first value, then a row of steps for each
// further frame.
bool append_deltas(ByteView data, size_t at, uint8_t width, std::vector<ClipTrack>& tracks) {
    const size_t packed = data.read<uint32_t>(at + 4), frames = data.read<uint16_t>(at + 8);
    const size_t floats = data.read<uint16_t>(packed), bits = data.read<uint8_t>(packed + 2);
    if (bits != 8 && bits != 16) return false;  // 4 exists in the program, not in these clips
    if (frames == 0) throw std::runtime_error("animation clip without frames");
    const size_t step_size = bits / 8;
    const ByteView steps = data.sub(packed + 4 + floats * 12, (frames - 1) * floats * step_size);
    const auto step = [&](size_t i) { return bits == 8 ? steps.read<uint8_t>(i) : steps.read<uint16_t>(i * 2); };
    for (size_t t = 0; t < floats / width; ++t) {
        ClipTrack track{data.read<uint16_t>(at + 0x0a + t * 2), width, std::vector<float>(frames * width)};
        for (size_t i = 0; i < width; ++i) {
            const size_t range = packed + 4 + (t * width + i) * 12;
            const float low = data.read<float>(range), size = data.read<float>(range + 4);
            float value = data.read<float>(range + 8);
            track.keys[i] = value;
            for (size_t k = 1; k < frames; ++k) {
                value += low + size * float(step((k - 1) * floats + t * width + i));
                track.keys[k * width + i] = value;
            }
        }
        tracks.push_back(std::move(track));
    }
    return true;
}

}  // namespace

bool append_tracks(ByteView data, size_t at, std::vector<ClipTrack>& tracks) {
    switch (data.read<uint16_t>(at)) {
        case kDeltaScalars:
            return append_deltas(data, at, 1, tracks);
        case kDeltaRotations:
            return append_deltas(data, at, 4, tracks);
        case kRotations:
            append_rotations(data, at, tracks);
            return true;
        case kVectors:
            append_values(data, at, 3, tracks);
            return true;
        case kScalars:
            append_values(data, at, 1, tracks);
            return true;
        default:
            return false;
    }
}

}  // namespace nfsu::clip_codec
