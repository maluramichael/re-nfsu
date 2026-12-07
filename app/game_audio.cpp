#include "game_audio.h"

#include <algorithm>

#include "audio/device.h"
#include "audio/stream_bank.h"
#include "core/log.h"

namespace nfsu::app {
namespace {

constexpr float kMenuMusic = 0.6f;
constexpr float kRaceMusic = 0.35f;  // leiser, damit Motor und Reifen durchkommen (eigener Wert)

}  // namespace

GameAudio::GameAudio(HWND window, const std::string& data_dir, bool mute) : data_dir_(data_dir) {
    if (mute) {
        log_line("Ton: abgeschaltet (-mute)");
        return;
    }
    device_ = audio::try_open_audio(window);
    if (!device_) return;
    for (int g = 0; g < audio::kSoundGroups; ++g) set_volume(static_cast<audio::SoundGroup>(g), volumes_[g]);
    music_ = std::make_unique<audio::MusicPlayer>(device_->mixer(), playlist_, [this](int song) {
        if (!music_bank_) music_bank_ = std::make_shared<audio::StreamBank>(audio::music_bank_path(data_dir_));
        return std::make_unique<audio::StreamSource>(music_bank_, audio::song_stream_index(song), false);
    });
    menu_ = std::make_unique<audio::SfxPlayer>(device_->mixer(), audio::menu_sound_paths(data_dir_));
    menu_->sample(audio::menu_sample(audio::MenuSound::Up));  // Bank jetzt laden, nicht beim ersten Tastendruck
}

GameAudio::~GameAudio() {
    // Stimmen vor dem Gerät freigeben; das Gerät hält den Mischfaden.
    if (device_) device_->mixer().stop_all();
    race_.reset();
    menu_.reset();
    music_.reset();
    device_.reset();
}

void GameAudio::set_volume(audio::SoundGroup group, float volume) {
    volumes_[static_cast<int>(group)] = std::clamp(volume, 0.0f, 1.0f);
    if (device_) device_->mixer().set_group_volume(group, volumes_[static_cast<int>(group)]);
}

void GameAudio::play_song(int song, float volume) {
    if (music_) music_->stop();
    music_ =
        device_->mixer().play(std::make_unique<audio::StreamSource>(music_bank(), audio::song_stream_index(song), true),
                              volume * options_.gain(VolumeKind::Music));
    music_level_ = volume;
}

void GameAudio::set_volumes(const GameOptions& options) {
    options_ = options;
    if (music_) music_->set_volume(music_level_ * options_.gain(VolumeKind::Music));
}

void GameAudio::play_menu_music() {
    end_race();
    if (music_) music_->enter(audio::MusicContext::Menu, kMenuMusic);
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
        engine_ = device_->mixer().play(std::make_unique<audio::SampleSource>(loop, true),
                                        0.3f * options_.gain(VolumeKind::Car));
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
    engine_->set_volume((0.25f + 0.2f * std::clamp(throttle, 0.0f, 1.0f)) * options_.gain(VolumeKind::Car));
}

std::shared_ptr<audio::Voice> GameAudio::play_movie(std::shared_ptr<const audio::PcmSound> sound) {
    stop_all();
    if (!device_ || !sound || sound->samples.empty()) return nullptr;
    return device_->mixer().play(std::make_unique<audio::SampleSource>(std::move(sound), false),
                                 options_.gain(VolumeKind::Speech));  // 0x5a4d13
}

void GameAudio::stop_all() {
    end_race();
    if (!device_) return;
    music_->stop();
    device_->mixer().stop_all();
}

}  // namespace nfsu::app
