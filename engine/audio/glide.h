#pragma once
// A value on its way from one level to another (0x532670 starts it, 0x5326f0 moves it on).

namespace nfsu::audio {

class Glide {
public:
    enum class Shape { Linear, SlowStart, SlowEnd };
    void start(float from, float to, float ms, Shape shape = Shape::Linear);
    void aim(float to) { to_ = to; }
    float step(float dt);
    float value() const { return value_; }
    bool done() const { return done_; }

private:
    float from_ = 0, to_ = 0, seconds_ = 0.01f, time_ = 0, value_ = 0;
    Shape shape_ = Shape::Linear;
    bool done_ = true;
};

}  // namespace nfsu::audio
