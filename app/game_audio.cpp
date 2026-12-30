#include "game_audio.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <numeric>

#include "audio/device.h"
#include "audio/song_titles.h"
#include "audio/stream_bank.h"
#include "core/log.h"

namespace nfsu::app {
namespace {

constexpr float kMenuMusic = 0.6f;
constexpr float kRaceMusic = 0.45f;  // own value: quieter, so that engine and tyres come through

// The speech bank of the chosen language. nullptr, with the reason in the log, if it is missing or does not fit
// the table of the original.
std::unique_ptr<audio::SpeechPlayer> open_speech(audio::Mixer& mixer, const std::string& data_dir,
                                                 const std::string& language) {
    try {
        audio::SpeechPicker picker(audio::original_speech_table(), uint32_t(std::time(nullptr)));
        const std::string path = audio::installed_speech_bank(data_dir, language);
        auto bank = std::make_shared<audio::StreamBank>(path);
        if (int(bank->count()) != picker.stream_count()) {
            log_line("Speech: off, the table has %d lines, %s has %u", picker.stream_count(), path.c_str(),
                     unsigned(bank->count()));
            return nullptr;
        }
        return std::make_unique<audio::SpeechPlayer>(mixer, std::move(picker), std::move(bank));
    } catch (const std::exception& e) {
        log_line("Speech: off, %s", e.what());
        return nullptr;
    }
}

constexpr size_t kSpecialStreams = 33;  // STRM_SpecialStream_MB

// A bank of streams. One that is missing leaves its sounds out, with the reason in the log.
std::shared_ptr<audio::StreamBank> open_streams(const std::string& path, size_t streams) {
    try {
        auto bank = std::make_shared<audio::StreamBank>(path);
        bank->stream(streams - 1);  // throws when the bank is shorter than the table expects
        return bank;
    } catch (const std::exception& e) {
        log_line("Streams of the city: off, %s", e.what());
        return nullptr;
    }
}

}  // namespace

GameAudio::GameAudio(HWND window, const std::string& data_dir, const std::string& language, AudioMode mode)
    : data_dir_(data_dir), playlist_(uint32_t(std::time(nullptr))) {
    if (mode.mute) {
        log_line("Ton: abgeschaltet (-mute)");
        return;
    }
    if (mode.record) {
        offline_ = std::make_unique<audio::Mixer>();
        mixer_ = offline_.get();
    } else {
        device_ = audio::try_open_audio(window);
        if (!device_) return;
        mixer_ = &device_->mixer();
    }
    mixer_->set_master_volume(master_);
    for (int g = 0; g < audio::kSoundGroups; ++g) set_volume(static_cast<audio::SoundGroup>(g), volumes_[g]);
    if (mode.music)
        music_ = std::make_unique<audio::MusicPlayer>(
            *mixer_, playlist_, [this](int song) -> std::unique_ptr<audio::PcmSource> {
                if (own_music_) return own_music_->open(song);
                if (!music_bank_) music_bank_ = std::make_shared<audio::StreamBank>(audio::music_bank_path(data_dir_));
                return std::make_unique<audio::StreamSource>(music_bank_, audio::song_stream_index(song), false);
            });
    else
        log_line("Ton: ohne Musik (-showcase-nomusic)");
    menu_ = std::make_unique<audio::SfxPlayer>(*mixer_, audio::menu_sound_paths(data_dir_));
    // Load both banks now, not at the first key.
    for (const MenuSound s : {MenuSound::Up, MenuSound::GarageLeft}) menu_->sample(audio::menu_sample(s));
    speech_ = open_speech(*mixer_, data_dir_, language);
}

GameAudio::~GameAudio() {
    // Stimmen vor dem Gerät freigeben; das Gerät hält den Mischfaden.
    if (mixer_) mixer_->stop_all();
    ambience_.reset();
    special_streams_.reset();
    engines_.reset();
    race_.reset();
    menu_.reset();
    speech_.reset();
    music_.reset();
    device_.reset();
}

void GameAudio::set_volume(audio::SoundGroup group, float volume) {
    volumes_[static_cast<int>(group)] = std::clamp(volume, 0.0f, 1.0f);
    if (mixer_) mixer_->set_group_volume(group, volumes_[static_cast<int>(group)]);
}

void GameAudio::set_volumes(const GameOptions& options) {
    master_ = options.slider(VolumeKind::Master);  // in effect: master times category (0x51cb70)
    if (mixer_) mixer_->set_master_volume(master_);
    set_volume(audio::SoundGroup::Music, options.slider(VolumeKind::Music));
    set_volume(audio::SoundGroup::Effects, options.slider(VolumeKind::Effects));
    set_volume(audio::SoundGroup::Engine, options.slider(VolumeKind::Car));
    set_volume(audio::SoundGroup::Speech, options.slider(VolumeKind::Speech));
    set_volume(audio::SoundGroup::Tire, options.slider(VolumeKind::Tire));
}

void GameAudio::open_music_folder(const std::string& folder) {
    if (folder.empty()) return;
    const auto start = std::chrono::steady_clock::now();
    auto music = std::make_unique<audio::OwnMusic>(folder);
    if (music->songs().empty()) {
        log_line("Music folder %s: no MP3 that can be played, the songs of the game play", folder.c_str());
        return;
    }
    own_music_ = std::move(music);
    const std::chrono::duration<double, std::milli> spent = std::chrono::steady_clock::now() - start;
    log_line("Music folder %s: %u songs, read in %.0f ms", folder.c_str(), unsigned(own_music_->songs().size()),
             spent.count());
}

void GameAudio::set_songs(const GameOptions& options) {
    playlist_.set_list(own_music_ ? own_song_list(own_music_->files(), options.own_songs) : options.songs);
}

frontend::SongName GameAudio::song_name(int song) const {
    if (!own_music_) {
        const audio::SongInfo& info = audio::song_info(song);
        return {info.title, info.artist, info.album, {}};
    }
    const audio::OwnSong& own = own_music_->songs().at(size_t(song));
    return {'"' + own.title + '"', own.artist, {}, own.file};  // in quotes like the songs of the game
}

std::vector<frontend::SongName> GameAudio::song_names() const {
    const int count = own_music_ ? int(own_music_->songs().size()) : kSongCount;
    std::vector<frontend::SongName> names;
    names.reserve(size_t(count));
    for (int song = 0; song < count; ++song) names.push_back(song_name(song));
    return names;
}

void GameAudio::preview_song(int song) {
    if (music_) music_->preview(song);
}

void GameAudio::end_preview() {
    if (music_) music_->end_preview();
}

void GameAudio::update(float dt) {
    if (music_) music_->update();
    if (speech_ && (!movie_ || movie_->finished())) speech_->update();
    if (!mixer_ || race_) return;
    menu_mix_.update(speech_ && speech_->busy(), volume(audio::SoundGroup::Speech), dt);
    mixer_->set_class_level(audio::SoundClass::Music, menu_mix_.music());
}

bool GameAudio::say(const std::string& cue) {
    return speech_ && speech_->say(cue);
}

void GameAudio::leave_speech_screen() {
    if (speech_) speech_->leave_screen();
}

std::optional<int> GameAudio::take_new_song() {
    const int song = music_ ? music_->song() : -1;
    if (song == announced_song_) return std::nullopt;
    announced_song_ = song;
    if (song < 0) return std::nullopt;
    return song;
}

void GameAudio::end_race() {
    ambience_.reset();
    special_streams_.reset();
    engines_.reset();
    race_.reset();
    race_sounds_ = audio::RaceSounds();
    if (mixer_) mixer_->reset_class_levels();
}

void GameAudio::play_menu_music() {
    end_race();
    if (music_) music_->enter(audio::MusicContext::Menu, kMenuMusic);
}

void GameAudio::menu_sound(MenuSound sound) {
    if (menu_) menu_->execute(audio::menu_command(sound));
}

void GameAudio::start_race(const RaceSoundSetup& setup) {
    const audio::RaceCarSound& car = setup.car;
    end_race();
    if (!mixer_) return;
    if (speech_) speech_->stop();
    menu_mix_ = {};
    race_mix_ = audio::RaceMix(setup.mix);
    race_mix_.apply(*mixer_);
    if (music_) music_->enter(audio::MusicContext::Race, kRaceMusic);
    const audio::BankPaths banks = audio::race_sound_paths(data_dir_, car);
    race_ = std::make_unique<audio::SfxPlayer>(*mixer_, banks);
    for (const audio::SampleRef ref : audio::race_samples(car.drift)) race_->sample(ref);
    engines_ = std::make_unique<audio::EngineSounds>(*mixer_, data_dir_, setup.engines);
    const auto seed = static_cast<uint32_t>(std::time(nullptr));
    race_sounds_ = audio::RaceSounds(setup.player, seed, setup.spheres, audio::load_race_sound_rules(banks));
    const audio::AmbienceTable& table = audio::original_ambience_table();
    const size_t stereo = static_cast<size_t>(std::accumulate(table.sizes.begin(), table.sizes.end(), 0));
    const size_t mono = table.noise_volumes.size() * static_cast<size_t>(table.noise_size);
    ambience_ = std::make_unique<audio::Ambience>(
        *mixer_,
        audio::AmbienceBanks{open_streams(audio::ambience_stereo_path(data_dir_), stereo),
                             open_streams(audio::ambience_mono_path(data_dir_), mono)},
        table, setup.ambience, seed);
    if (setup.special_streams)
        special_streams_ = std::make_unique<audio::SpecialStreams>(
            *mixer_, open_streams(audio::special_stream_path(data_dir_), kSpecialStreams), seed);
    log_line("Ton: Auto %d, Motor %d, Reifen %d, Nitro %d%s", car.car_index, car.engine_level, car.tyre_level,
             car.nitrous_level, car.drift ? ", Drift" : "");
}

void GameAudio::race_frame(const audio::RaceSoundInput& in, const audio::EngineFrame& engines, float dt) {
    if (race_) {
        // Without music (-showcase-nomusic) nothing has to make room for it.
        race_mix_.set_music_slider(music_ ? volume(audio::SoundGroup::Music) : 0);
        race_mix_.update(in, dt);
        race_mix_.apply(*mixer_);
        race_->execute(race_sounds_.update(in, dt));
    }
    if (engines_) engines_->update(engines, dt);
    if (ambience_) ambience_->update(in, dt);
    if (special_streams_) special_streams_->update(in);
}

void GameAudio::results_frame(const audio::RaceSoundInput& city, float dt) {
    audio::RaceSoundInput silent;
    silent.paused = true;
    audio::EngineFrame engines;
    engines.paused = true;
    if (race_) race_->execute(race_sounds_.update(silent, dt));
    if (engines_) engines_->update(engines, dt);
    if (ambience_) ambience_->update(city, dt);
}

std::shared_ptr<audio::Voice> GameAudio::play_movie(std::shared_ptr<const audio::PcmSound> sound) {
    stop_all();
    // A film has one sound track with its music in it: without music (no music_) the films are silent.
    if (!mixer_ || !music_ || !sound || sound->samples.empty()) return nullptr;
    movie_ =
        mixer_->play(std::make_unique<audio::SampleSource>(std::move(sound), false), 1.0f, audio::SoundGroup::Speech);
    return movie_;
}

void GameAudio::stop_all() {
    end_race();
    if (!mixer_) return;
    if (music_) music_->stop();
    mixer_->stop_all();
}

}  // namespace nfsu::app
