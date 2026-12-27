#pragma once
// Random numbers of the sounds. A generator of their own: a sound must never move the random numbers of the simulation,
// or races would no longer run bit for bit the same.
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

namespace nfsu::audio {

class SoundRandom {
public:
    explicit SoundRandom(uint32_t seed) : state_(seed ? seed : 1) {}

    // 0..n-1
    int below(int n) { return static_cast<int>(next() % static_cast<uint32_t>(n)); }
    float between(float low, float high) {
        return low + (high - low) * (static_cast<float>(next() >> 8) / 16777216.0f);
    }

private:
    uint32_t next() {  // xorshift32
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }
    uint32_t state_;
};

// Chooses one of the streams of a group at random and none twice until all of the group were heard (0x5396a0).
class UnheardPicker {
public:
    explicit UnheardPicker(uint32_t seed) : random_(seed) {}
    // 0..count-1, count > 0
    int pick(int group, int count);

private:
    SoundRandom random_;
    std::map<int, std::vector<bool>> heard_;  // per group
};

}  // namespace nfsu::audio
