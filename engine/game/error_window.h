#pragma once
// The controller parts of the original's drivers: an error, its mean and its slope over the last frames (0x584180,
// filled inline in 0x45e7b0 and 0x45e970).
#include <algorithm>
#include <array>
#include <cstddef>

namespace nfsu {

template <size_t N>
class ErrorWindow {
public:
    void add(float error, float dt) {
        const float before = count_ ? samples_[0].error : error;
        std::move_backward(samples_.begin(), samples_.end() - 1, samples_.end());
        samples_[0] = {error, (before + error) * 0.5f * dt, dt > 0 ? (error - before) / dt : 0.0f, dt};
        count_ = std::min(count_ + 1, N);
    }
    void clear() { *this = {}; }

    float error() const { return samples_[0].error; }
    // Area under the error over the time, times frames / 30 (controller +0x78).
    float integral() const {
        float area = 0, time = 0;
        for (size_t i = 0; i < count_; ++i) area += samples_[i].area, time += samples_[i].dt;
        return time > 0 ? area * float(count_) / (time * kIntegralFrames) : 0.0f;
    }
    // Mean change per second.
    float slope() const {
        float sum = 0;
        for (size_t i = 0; i < count_; ++i) sum += samples_[i].slope;
        return count_ ? sum / float(count_) : 0.0f;
    }

private:
    static constexpr float kIntegralFrames = 30.0f;
    struct Sample {
        float error = 0, area = 0, slope = 0, dt = 0;
    };
    // The original keeps running sums, here they are added up anew: the same but for the rounding.
    std::array<Sample, N> samples_{};
    size_t count_ = 0;
};

}  // namespace nfsu
