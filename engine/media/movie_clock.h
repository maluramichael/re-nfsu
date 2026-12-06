#pragma once
// Stelle der Filmwiedergabe in Sekunden. Der Schritt kommt aus der einen Zeitquelle (core/frame_clock.h); läuft Ton,
// gibt er den Takt vor. Ohne Dekoder und Spieldaten, damit der Gleichlauf getestet werden kann.
#include <cmath>

namespace nfsu::media {

class MovieClock {
public:
    // Ab dieser Abweichung springt das Bild zum Ton.
    static constexpr double kTolerance = 0.25;

    void advance(double dt) { seconds_ += dt; }
    // Die Uhr an den hörbaren Ton angleichen. Noch nichts hörbar (<= 0): nichts tun.
    void follow_audio(double heard_seconds) {
        if (heard_seconds > 0 && std::fabs(heard_seconds - seconds_) > kTolerance) seconds_ = heard_seconds;
    }
    double seconds() const { return seconds_; }

private:
    double seconds_ = 0;
};

}  // namespace nfsu::media
