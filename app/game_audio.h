#pragma once
// Ton für die Modi: Menümusik, Rennlied und Motorschleife über engine/audio.
// Ohne Tongerät oder ohne Tondateien bleibt alles stumm, das Spiel läuft weiter (Meldung ins Log).
#include <windows.h>

#include <memory>
#include <string>

#include "audio/mixer.h"

namespace nfsu::audio {
class AudioDevice;
}

namespace nfsu::app {

class GameAudio {
public:
    GameAudio(HWND window, const std::string& data_dir, bool mute);
    ~GameAudio();
    GameAudio(const GameAudio&) = delete;
    GameAudio& operator=(const GameAudio&) = delete;

    bool available() const { return device_ != nullptr; }

    // Regler 0..1 je Gruppe (Optionsmenü), gemerkt auch ohne Tongerät; Vorgabe wie im Original 0.9.
    void set_volume(audio::SoundGroup group, float volume);
    float volume(audio::SoundGroup group) const { return volumes_[static_cast<int>(group)]; }

    // Erstes Menülied (Lied 19 = Strom 20) im Kreis, alles andere aus.
    void play_menu_music();
    // Rennen: Menümusik aus, Lied song (0..18) leiser, Motorschleife der Familie des Autos (car_index wie RideInfo+0).
    void start_race(int song, int car_index);
    // Motor je Bild: Drehzahl 0..1 zwischen Leerlauf und Höchstdrehzahl, Gas 0..1.
    void set_engine(float rpm_fraction, float throttle);
    void stop_all();
    // Tonspur eines Films, alles andere aus. nullptr ohne Tongerät oder ohne Ton.
    std::shared_ptr<audio::Voice> play_movie(std::shared_ptr<const audio::PcmSound> sound);

private:
    std::shared_ptr<audio::StreamBank> music_bank();
    void play_song(int song, float volume);

    std::string data_dir_;
    std::unique_ptr<audio::AudioDevice> device_;
    std::shared_ptr<audio::StreamBank> music_bank_;
    std::shared_ptr<audio::Voice> music_;
    std::shared_ptr<audio::Voice> engine_;
    float volumes_[audio::kSoundGroups] = {audio::kDefaultGroupVolume, audio::kDefaultGroupVolume,
                                           audio::kDefaultGroupVolume};
};

}  // namespace nfsu::app
