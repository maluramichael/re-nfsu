#pragma once
// Einblendung des laufenden Lieds auf Chyron.fng (Global/GLOBALB.BUN): Titel und Interpret, 5,2 s, dann 1 s
// Ausblenden (Chyron-Bildschirm 0x4d74c0, Zeiten 0x6b6adc und 0x6b6ae0). Die Texte reicht der Aufrufer herein
// (audio/song_titles.h). Das Album bleibt leer. Ohne Grafik; gezeichnet wird player().
#include <memory>
#include <string>

#include "frontend/feng_player.h"

namespace nfsu::frontend {

class SongChyron {
public:
    SongChyron() = default;
    // package: Chyron.fng, wird kopiert. nullptr: es wird nie etwas gezeigt.
    explicit SongChyron(const FengPackage* package);

    // Neues Lied: die Einblendung beginnt von vorn.
    void show(const std::string& title, const std::string& artist);
    void update(float seconds);
    // nullptr, wenn gerade nichts zu zeigen ist.
    const PackagePlayer* player() const { return player_.get(); }

private:
    void run_all(const char* script);

    std::unique_ptr<FengPackage> package_;  // vor dem Player: er zeigt hinein
    std::unique_ptr<PackagePlayer> player_;
    float age_ = 0;
};

}  // namespace nfsu::frontend
