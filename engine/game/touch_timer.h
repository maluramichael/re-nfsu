#pragma once
// How long something has been touching one end of a car. The original keeps a record for each body that touches it,
// with the time of its first touch, and drops it after 0.3 s without a new one (Speed.exe 1.4, list 0x779be0). Own
// simplification: one timer for each end, so a touch goes on when another body takes over.

namespace nfsu {

class TouchTimer {
public:
    void update(bool touched, double dt) {
        lasted_ += dt;
        since_touch_ = touched ? 0.0 : since_touch_ + dt;
        if (touched && !touching_) lasted_ = 0;
        touching_ = touched || (touching_ && since_touch_ <= kGap);
    }
    // s since the first touch, 0 without one.
    [[nodiscard]] double seconds() const { return touching_ ? lasted_ : 0.0; }

private:
    static constexpr double kGap = 0.3;  // s (0x7000d8)

    bool touching_ = false;
    double lasted_ = 0;
    double since_touch_ = 0;
};

}  // namespace nfsu
