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
    start(playlist_.next(context));
}

void MusicPlayer::preview(int song) {
    playlist_.previewed(song);
    start(playlist_.mode(song) == SongMode::Off ? -1 : song);
    previewing_ = true;
}

void MusicPlayer::end_preview() {
    if (previewing_) start(playlist_.next(context_));
}

void MusicPlayer::update() {
    if (voice_ && voice_->finished()) start(playlist_.next(context_));
}

void MusicPlayer::stop() {
    if (voice_) voice_->stop();
    voice_.reset();
    song_ = -1;
    previewing_ = false;
}

void MusicPlayer::start(int song) {
    stop();
    if (song < 0 || song >= kSongCount) return;
    try {
        std::unique_ptr<PcmSource> source = factory_(song);
        if (!source) return;
        voice_ = mixer_.play(std::move(source), volume_, SoundGroup::Music);
        song_ = song;
        log_line("Ton: Lied %d (Strom %d), %s", song, song_stream_index(song),
                 context_ == MusicContext::Menu ? "Menü" : "Rennen");
    } catch (const std::exception& e) {
        log_line("Ton: Lied %d: %s", song, e.what());
    }
}

}  // namespace nfsu::audio
