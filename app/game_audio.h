#pragma once
// Ton für die Modi: EA Trax, Fahr- und Menügeräusche über engine/audio. Was wann klingt, entscheidet
// engine/audio (race_sounds.h, playlist.h); hier nur Gerät, Bänke und die Lautstärkeregler.
// Ohne Tongerät oder ohne Tondateien bleibt alles stumm, das Spiel läuft weiter (Meldung ins Log).
#include "platform/os.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/ambience.h"
#include "audio/engine_sound.h"
#include "audio/game_sounds.h"
#include "audio/menu_mix.h"
#include "audio/mixer.h"
#include "audio/music_player.h"
#include "audio/own_music.h"
#include "audio/playlist.h"
#include "audio/race_mix.h"
#include "audio/race_sounds.h"
#include "audio/sfx_player.h"
#include "audio/special_streams.h"
#include "audio/speech.h"
#include "config/game_options.h"
#include "frontend/song_text.h"

namespace nfsu::audio {
class AudioDevice;
}

namespace nfsu::app {

// Wie der Ton läuft. mute: gar kein Ton. record: kein Tongerät, der Mischer wird von der Aufnahme (app/recorder.h)
// gepumpt. music = false (-showcase-nomusic): kein EA Trax, keine Liedeinblendung und stumme Filme (ihre Tonspur
// trägt Musik), Effekte, Motor und Menüsprache bleiben.
struct AudioMode {
    bool mute = false;
    bool record = false;
    bool music = true;
};

// What a race sounds like: the player's car, every racer (the player first) and the city around the track.
struct RaceSoundSetup {
    audio::RaceCarSound car;
    audio::RaceSoundCar player;
    std::vector<audio::EngineCar> engines;  // engine_cars in race_sound_input.h
    audio::AmbienceTrack ambience;
    bool special_streams = false;                 // a drag race or a track with the train or the plane
    std::vector<SoundSphere> spheres;             // sound_spheres in race_sound_input.h
    audio::MixState mix = audio::MixState::Road;  // Drift, Drag or Road
};

class GameAudio {
public:
    GameAudio(HWND window, const std::string& data_dir, const std::string& language, AudioMode mode);
    ~GameAudio();
    GameAudio(const GameAudio&) = delete;
    GameAudio& operator=(const GameAudio&) = delete;

    bool available() const { return mixer_ != nullptr; }
    audio::Mixer* mixer() { return mixer_; }
    // Aufnahme: kein Tongerät, also auch kein Vorlauf, den der Film ausgleichen müsste.
    bool offline() const { return offline_ != nullptr; }
    // Die sechs Regler aus OPTIONS > AUDIO, wirken sofort, auch auf laufende Stimmen.
    void set_volumes(const GameOptions& options);

    // Regler 0..1 je Gruppe, gemerkt auch ohne Tongerät; Vorgabe wie im Original 0.9.
    void set_volume(audio::SoundGroup group, float volume);
    float volume(audio::SoundGroup group) const { return volumes_[static_cast<int>(group)]; }

    // The MP3s of this folder (UTF-8) replace the songs of the game. Empty, missing or without a playable file: the
    // songs of the game. Before set_songs.
    void open_music_folder(const std::string& folder);
    // EA Trax: switches, order and play mode of the songs that play, also without a sound device.
    void set_songs(const GameOptions& options);
    // Title and artist of every song, by its number.
    std::vector<frontend::SongName> song_names() const;
    frontend::SongName song_name(int song) const;
    void preview_song(int song);
    void end_preview();

    // Each frame: the next song and the next spoken line, the music steps back while the menu speaks.
    void update(float dt);
    // Lied, das seit dem letzten Aufruf neu angefangen hat, für die Einblendung. Ohne Ton nie.
    std::optional<int> take_new_song();

    // Menü: Menülieder der Liste, Fahrgeräusche aus.
    void play_menu_music();
    void menu_sound(audio::MenuSound sound);
    // Menu speech (audio/speech.h). say: false if there is no speech or nothing for this cue.
    bool say(const std::string& cue);
    void leave_speech_screen();
    // Rennen: Rennlieder der Liste, Bänke für das Auto laden.
    void start_race(const RaceSoundSetup& setup);
    // Je Bild im Rennen (auch in der Pause, in.paused).
    void race_frame(const audio::RaceSoundInput& in, const audio::EngineFrame& engines, float dt);
    // Behind the pages after a race: the sounds of the cars are silent, the city is heard at city.position.
    void results_frame(const audio::RaceSoundInput& city, float dt);
    // Fahrgeräusche aus (Rennen verlassen); Musik und der letzte Menüton laufen weiter.
    void end_race();
    void stop_all();
    // Tonspur eines Films, alles andere aus. nullptr ohne Tongerät oder ohne Ton.
    std::shared_ptr<audio::Voice> play_movie(std::shared_ptr<const audio::PcmSound> sound);

private:
    std::string data_dir_;
    std::unique_ptr<audio::AudioDevice> device_;
    std::unique_ptr<audio::Mixer> offline_;
    audio::Mixer* mixer_ = nullptr;  // der Mischer von device_ oder offline_, nullptr ohne Ton
    audio::MusicPlaylist playlist_;
    std::shared_ptr<audio::StreamBank> music_bank_;
    std::unique_ptr<audio::OwnMusic> own_music_;  // nullptr: the songs of the game
    // Sie halten Stimmen oder den Mischer des Geräts: vor ihm abbauen.
    std::unique_ptr<audio::MusicPlayer> music_;
    int announced_song_ = -1;
    std::unique_ptr<audio::SfxPlayer> menu_;
    std::unique_ptr<audio::SfxPlayer> race_;
    std::unique_ptr<audio::EngineSounds> engines_;
    std::unique_ptr<audio::Ambience> ambience_;
    std::unique_ptr<audio::SpecialStreams> special_streams_;  // null: this race has none
    std::unique_ptr<audio::SpeechPlayer> speech_;
    std::shared_ptr<audio::Voice> movie_;  // speech waits for the film to end
    audio::RaceSounds race_sounds_;
    audio::RaceMix race_mix_;
    audio::MenuMix menu_mix_;
    float master_ = audio::kDefaultGroupVolume;  // the player's
    float volumes_[audio::kSoundGroups] = {audio::kDefaultGroupVolume, audio::kDefaultGroupVolume,
                                           audio::kDefaultGroupVolume, audio::kDefaultGroupVolume,
                                           audio::kDefaultGroupVolume};
};

}  // namespace nfsu::app
