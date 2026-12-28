#include "audio/music_player.h"

#include <exception>

#include "core/log.h"

namespace nfsu::audio {

MusicPlayer::MusicPlayer(Mixer& mixer, MusicPlaylist& playlist, Factory factory)
    : mixer_(mixer), playlist_(playlist), factory_(std::move(factory)) {}

void MusicPlayer::enter(MusicContext context, float volume) {
    volume_ = volume;
    if (voice_ && !voice_->finished() && context == context_) {
        voice_->set_volume(volume);
        return;
    }
    context_ = context;
    play_next();
}

void MusicPlayer::preview(int song) {
    playlist_.previewed(song);
    start(playlist_.mode(song) == SongMode::Off ? -1 : song);
    previewing_ = true;
}

void MusicPlayer::end_preview() {
    if (previewing_) play_next();
}

void MusicPlayer::update() {
    if (voice_ && voice_->finished()) play_next();
}

void MusicPlayer::stop() {
    if (voice_) voice_->stop();
    voice_.reset();
    song_ = -1;
    previewing_ = false;
}

void MusicPlayer::play_next() {
    const size_t tries = playlist_.list().own ? playlist_.list().entries.size() : 1;
    for (size_t i = 0; i < tries; ++i)
        if (start(playlist_.next(context_))) return;
}

bool MusicPlayer::start(int song) {
    stop();
    if (song < 0 || size_t(song) >= playlist_.list().entries.size()) return false;
    try {
        std::unique_ptr<PcmSource> source = factory_(song);
        if (!source) return false;
        voice_ = mixer_.play(std::move(source), volume_, SoundGroup::Music, SoundClass::Music);
        song_ = song;
        const char* const place = context_ == MusicContext::Menu ? "Menü" : "Rennen";
        if (playlist_.list().own)
            log_line("Music: song %d of the music folder, %s", song + 1, place);
        else
            log_line("Ton: Lied %d (Strom %d), %s", song, song_stream_index(song), place);
        return true;
    } catch (const std::exception& e) {
        log_line("Ton: Lied %d: %s", song, e.what());
        return false;
    }
}

}  // namespace nfsu::audio
