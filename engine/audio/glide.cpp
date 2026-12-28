#include "audio/glide.h"

namespace nfsu::audio {

void Glide::start(float from, float to, float ms, Shape shape) {
    from_ = value_ = from;
    to_ = to;
    seconds_ = ms > 0 ? ms * 0.001f : 0.01f;
    time_ = 0;
    shape_ = shape;
    done_ = false;
}

float Glide::step(float dt) {
    if (done_) return value_;
    time_ += dt;
    if (time_ > seconds_) {
        done_ = true;
        return value_ = to_;
    }
    float t = time_ / seconds_;
    if (shape_ == Shape::SlowStart) t = t * t;
    if (shape_ == Shape::SlowEnd) t = 1 - (1 - t) * (1 - t);
    return value_ = from_ + (to_ - from_) * t;
}

}  // namespace nfsu::audio
