#include "media/movie_player.h"

#include <algorithm>

namespace nfsu::media {

bool MoviePlayer::advance(double dt) {
    clock_.advance(dt);
    // Bild i steht ab i * Bilddauer.
    const size_t due = (std::min)(size_t(clock_.seconds() / movie_.frame_seconds()) + 1, movie_.frame_count());
    bool changed = false;
    while (decoded_ < due) {
        frame_ = &decoder_.decode(movie_.video_chunk(decoded_));
        ++decoded_;
        changed = true;
    }
    return changed;
}

void MoviePlayer::follow_audio(double heard_seconds) {
    // Zurück geht die Uhr höchstens bis zum schon dekodierten Bild, dann wartet das Bild auf den Ton.
    clock_.follow_audio(heard_seconds);
}

}  // namespace nfsu::media
