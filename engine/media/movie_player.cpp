#include "media/movie_player.h"

#include <algorithm>
#include <cmath>

namespace nfsu::media {

bool MoviePlayer::advance(double dt) {
    clock_ += dt;
    // Bild i steht ab i * Bilddauer.
    const size_t due = (std::min)(size_t(clock_ / movie_.frame_seconds()) + 1, movie_.frame_count());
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
    if (heard_seconds > 0 && std::fabs(heard_seconds - clock_) > 0.25) clock_ = heard_seconds;
}

}  // namespace nfsu::media
