#include "game_audio.h"

#include <algorithm>
#include <exception>
#include <stdexcept>

#include "audio/device.h"
#include "audio/game_sounds.h"
#include "audio/mixer.h"
#include "audio/sound_bank.h"
#include "audio/stream_bank.h"
#include "core/log.h"

namespace nfsu::app {

GameAudio::GameAudio(HWND window, const std::string& data_dir, bool mute) : data_dir_(data_dir) {
    if (mute) {
        log_line("Ton: abgeschaltet (-mute)");
        return;
    }
    device_ = audio::try_open_audio(window);
    for (int g = 0; g < audio::kSoundGroups; ++g) set_volume(static_cast<audio::SoundGroup>(g), volumes_[g]);
}

void GameAudio::set_volume(audio::SoundGroup group, float volume) {
    volumes_[static_cast<int>(group)] = std::clamp(volume, 0.0f, 1.0f);
    if (device_) device_->mixer().set_group_volume(group, volumes_[static_cast<int>(group)]);
}

GameAudio::~GameAudio() {
    // Stimmen vor dem Gerät freigeben; das Gerät hält den Mischfaden.
    if (device_) device_->mixer().stop_all();
    engine_.reset();
    music_.reset();
    device_.reset();
}

std::shared_ptr<audio::StreamBank> GameAudio::music_bank() {
    if (!music_bank_) music_bank_ = std::make_shared<audio::StreamBank>(audio::music_bank_path(data_dir_));
    return music_bank_;
}

void GameAudio::play_song(int song, float volume) {
    if (music_) music_->stop();
    music_ =
        device_->mixer().play(std::make_unique<audio::StreamSource>(music_bank(), audio::song_stream_index(song), true),
                              volume, audio::SoundGroup::Music);
}

void GameAudio::play_menu_music() {
    if (!device_) return;
    try {
        if (engine_) engine_->stop();
        engine_.reset();
        play_song(audio::kFirstMenuSong, 0.6f);
    } catch (const std::exception& e) {
        log_line("Ton: Menümusik: %s", e.what());
    }
}

void GameAudio::start_race(int song, int car_index) {
    if (!device_) return;
    try {
        play_song(std::clamp(song, 0, audio::kFirstMenuSong - 1), 0.35f);
    } catch (const std::exception& e) {
        log_line("Ton: Rennlied: %s", e.what());
    }
    try {
        if (engine_) engine_->stop();
        int family = audio::engine_family_for_car(car_index);
        if (family < 0) family = 0;
        const audio::SoundBank bank = audio::SoundBank::load(audio::engine_bank_path(data_dir_, family, 0));
        if (bank.samples().empty()) throw std::runtime_error("Motorbank ohne Proben");
        auto loop = std::make_shared<audio::PcmSound>(bank.decode(bank.samples()[0]));
        engine_ =
            device_->mixer().play(std::make_unique<audio::SampleSource>(loop, true), 0.3f, audio::SoundGroup::Engine);
        log_line("Ton: Motor Familie %d (Auto %d)", family, car_index);
    } catch (const std::exception& e) {
        log_line("Ton: Motor: %s", e.what());
    }
}

void GameAudio::set_engine(float rpm_fraction, float throttle) {
    if (!engine_) return;
    // Eigene Näherung: eine Schleife, Tonhöhe linear über die Drehzahl. Die Stimmketten des Originals
    // (sound.md Abschnitt 5) sind nicht nachgebaut.
    const float r = std::clamp(rpm_fraction, 0.0f, 1.0f);
    engine_->set_pitch(0.6f + r * 1.4f);
    engine_->set_volume(0.25f + 0.2f * std::clamp(throttle, 0.0f, 1.0f));
}

std::shared_ptr<audio::Voice> GameAudio::play_movie(std::shared_ptr<const audio::PcmSound> sound) {
    stop_all();
    if (!device_ || !sound || sound->samples.empty()) return nullptr;
    return device_->mixer().play(std::make_unique<audio::SampleSource>(std::move(sound), false), 1.0f);
}

void GameAudio::stop_all() {
    if (!device_) return;
    device_->mixer().stop_all();
    music_.reset();
    engine_.reset();
}

}  // namespace nfsu::app
