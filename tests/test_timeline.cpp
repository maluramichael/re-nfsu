// Pflichttests zur Zeitquelle (re-playbook HANDBUCH.md Abschnitt 28): Ton und Bild stehen an derselben Stelle nach
// dem Überspringen, nach dem Laden, nach einem Szenenwechsel, bei 50 und 60 Hz und im Zeitraffer. Das Ton-Doppel
// meldet seine Position wie die Stimme des Mischers; Bild und Takt sind die echten Bausteine (core/frame_clock.h,
// media/movie_clock.h). Ohne Spieldaten.
#include <cmath>

#include "check.h"
#include "core/frame_clock.h"
#include "media/movie_clock.h"

namespace nfsu::test {
namespace {

// Ton-Doppel: spielt in echter Zeit, unabhängig vom Zeitraffer.
struct FakeVoice {
    double position = 0;
    void play(double real_seconds) { position += real_seconds; }
};

// Wie app/movie_mode.cpp: je Bild Schritt aus der Zeitquelle, mit Ton folgt das Bild dem Ton.
struct Playback {
    media::MovieClock clock;
    FakeVoice voice;
    bool sound = true;
    bool started = false;

    void frame(float dt, double real_seconds) {
        double step = dt;
        if (!started) {  // Ton und Bild beginnen zusammen, das erste dt gehört noch zum Laden
            started = true;
            step = 0;
        } else if (sound) {
            voice.play(real_seconds);
            clock.follow_audio(voice.position);
        }
        clock.advance(step);
    }
};

double run(Playback& p, FrameClock& source, double& now, double seconds, double hz) {
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): nie negativ
    for (int i = 0; i < int(seconds * hz + 0.5); ++i) {
        now += 1.0 / hz;
        p.frame(source.step(now), 1.0 / hz);
    }
    return std::fabs(p.clock.seconds() - p.voice.position);
}

}  // namespace

NFSU_TEST(timeline_sync_after_skip) {
    double now = 0;
    FrameClock source(now, 1);
    Playback first;
    run(first, source, now, 3, 60);
    // Überspringen: der nächste Film bekommt Bild und Ton neu, beide bei null.
    Playback next;
    check(run(next, source, now, 2, 60) <= media::MovieClock::kTolerance,
          "nach dem Überspringen laufen Ton und Bild zusammen");
    check(std::fabs(next.clock.seconds() - 2) < 0.05, "der neue Film steht bei seinen 2 s, nicht bei 5");
}

NFSU_TEST(timeline_sync_after_load) {
    double now = 0;
    FrameClock source(now, 1);
    Playback p;
    run(p, source, now, 1, 60);
    now += 30;  // Laden: 30 s ohne Bild
    source.jump(now);
    check(source.step(now + 1.0 / 60) < 0.02f, "nach jump() kein Sprung im Schritt");
    check(run(p, source, now, 1, 60) <= media::MovieClock::kTolerance, "Ton und Bild nach dem Laden zusammen");
    // Ohne jump() deckelt die Zeitquelle den Schritt trotzdem.
    check(source.step(now + 30) <= float(FrameClock::kMaxStep), "ein Ruckler ist höchstens kMaxStep lang");
}

NFSU_TEST(timeline_sync_after_scene_change) {
    double now = 0;
    FrameClock source(now, 1);
    for (int i = 0; i < 600; ++i) source.step(now += 1.0 / 60);  // 10 s Menü davor
    now += 2;                                                    // Moduswechsel: Film öffnen
    source.jump(now);
    Playback p;
    check(run(p, source, now, 3, 60) <= media::MovieClock::kTolerance, "Film nach dem Menü beginnt synchron");
    check(std::fabs(p.clock.seconds() - 3) < 0.05, "die Menüzeit zählt nicht zum Film");
}

NFSU_TEST(timeline_sync_at_50_and_60_hz) {
    for (const double hz : {50.0, 60.0}) {
        double now = 0;
        FrameClock source(now, 1);
        Playback p;
        check(run(p, source, now, 120, hz) <= media::MovieClock::kTolerance,
              "zwei Minuten bei " + std::to_string(int(hz)) + " Hz ohne Davonlaufen");
        Playback silent;
        silent.sound = false;
        run(silent, source, now, 10, hz);
        check(std::fabs(silent.clock.seconds() - 10) < 0.05,
              "ohne Ton gleiche Dauer bei " + std::to_string(int(hz)) + " Hz");
    }
}

NFSU_TEST(timeline_sync_in_fast_forward) {
    // Zeitraffer: der Ton läuft nicht schneller mit, deshalb bleibt er stumm (app/movie_mode.cpp) und das Bild
    // folgt allein der Zeitquelle.
    double now = 0;
    FrameClock source(now, 4);
    Playback p;
    p.sound = false;
    run(p, source, now, 5, 60);
    check(std::fabs(p.clock.seconds() - 20) < 0.1, "5 s bei -speed 4 sind 20 s Film");
    // Mit Ton würde das Bild zurückgezogen: genau deshalb ist er stumm.
    Playback wrong;
    FrameClock source2(now, 4);
    run(wrong, source2, now, 5, 60);
    check(wrong.clock.seconds() < 19, "Gegenprobe: mit Ton käme der Zeitraffer nicht voran");
}

}  // namespace nfsu::test
