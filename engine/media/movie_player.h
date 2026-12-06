#pragma once
// Takt der Wiedergabe ohne Ton- und Grafikausgabe: aus der verstrichenen Zeit folgt, welches Bild zu zeigen ist.
// Liegt die Wiedergabe zurück (Ruckler), werden die fehlenden Bilder dekodiert und übersprungen.
#include <cstddef>

#include "media/ea_movie.h"
#include "media/mad_decoder.h"
#include "media/movie_clock.h"

namespace nfsu::media {

class MoviePlayer {
public:
    // movie muss länger leben als der Spieler.
    explicit MoviePlayer(const EaMovie& movie) : movie_(movie) {}

    // dt Sekunden weiter. true, wenn ein neues Bild vorliegt. Das erste Bild kommt mit dem ersten Aufruf.
    // Wirft bei kaputten Bilddaten.
    bool advance(double dt);
    // Die Uhr an den hörbaren Ton angleichen, wenn sie um mehr als eine Viertelsekunde abweicht.
    void follow_audio(double heard_seconds);

    const YuvFrame* frame() const { return frame_; }  // nullptr vor dem ersten advance
    size_t decoded_frames() const { return decoded_; }
    double seconds() const { return clock_.seconds(); }
    bool finished() const { return clock_.seconds() >= movie_.duration(); }

private:
    const EaMovie& movie_;
    MadDecoder decoder_;
    const YuvFrame* frame_ = nullptr;
    size_t decoded_ = 0;
    MovieClock clock_;
};

}  // namespace nfsu::media
