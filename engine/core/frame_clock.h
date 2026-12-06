#pragma once
// Die eine Zeitquelle (re-playbook HANDBUCH.md Abschnitt 28): Logik, Bild und Ton bekommen ihren Schritt von hier,
// keine Szene fragt selbst die Uhr. Die Hauptschleife (app/main.cpp) füttert sie mit der Uhr oder mit festen
// Schritten (-fixed-dt, -turbo). Sprünge (Szenenwechsel, Laden) gehen über jump().
//
// Abweichung vom Baustein re/timeline.h des Playbooks: variabler Schritt statt fester Ticks, weil das Spiel je Bild
// zeichnet und die Fahrphysik ohnehin in eigenen festen Teilschritten rechnet (game/race_simulation.h).
#include <algorithm>

namespace nfsu {

class FrameClock {
public:
    // Nach einem Ruckler oder Laden nie mehr als das auf einmal.
    static constexpr double kMaxStep = 0.1;

    // now: Sekunden der Quelle beim Start. scale: Zeitraffer (-speed), 1 = echte Zeit.
    FrameClock(double now, float scale) : last_(now), scale_(scale) {}

    // Schritt für dieses Bild in Spielsekunden.
    float step(double now) {
        const double real = (std::min)((std::max)(now - last_, 0.0), kMaxStep);
        last_ = now;
        return static_cast<float>(real) * scale_;
    }

    // Szenenwechsel, Laden: die dabei verstrichene Zeit gehört keinem Modus.
    void jump(double now) { last_ = now; }

private:
    double last_;
    float scale_;
};

}  // namespace nfsu
