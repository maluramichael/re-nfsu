#pragma once
// Spielt die EA-Trax-Liste auf dem Mischer ab: ein Lied zu Ende, dann das nächste. Woher die Proben kommen,
// bestimmt der Aufrufer (App: Musikstrombank, Tests: kurze künstliche Quellen).
#include <functional>
#include <memory>

#include "audio/mixer.h"
#include "audio/playlist.h"

namespace nfsu::audio {

class MusicPlayer {
public:
    // Quelle für Lied 0..25. Darf nullptr liefern oder werfen, dann bleibt die Musik aus.
    using Factory = std::function<std::unique_ptr<PcmSource>(int song)>;

    // mixer und playlist müssen den Spieler überleben.
    MusicPlayer(Mixer& mixer, MusicPlaylist& playlist, Factory factory);
    ~MusicPlayer() { stop(); }
    MusicPlayer(const MusicPlayer&) = delete;
    MusicPlayer& operator=(const MusicPlayer&) = delete;

    // Ort betreten: läuft schon ein Lied dieses Orts, bleibt es, sonst kommt das nächste der Liste.
    void enter(MusicContext context, float volume);
    // Probehören: genau dieses Lied, danach geht es mit der Liste weiter.
    void preview(int song);
    // Je Bild: ist das Lied zu Ende, startet das nächste.
    void update();
    void stop();

    int song() const { return song_; }  // laufendes Lied, -1 keines

private:
    void start(int song);

    Mixer& mixer_;
    MusicPlaylist& playlist_;
    Factory factory_;
    std::shared_ptr<Voice> voice_;
    MusicContext context_ = MusicContext::Menu;
    float volume_ = 1.0f;
    int song_ = -1;
};

}  // namespace nfsu::audio
