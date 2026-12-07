#pragma once
// Führt die Befehle aus race_sounds.h auf dem Mischer aus: lädt die Bänke, merkt sich dekodierte Proben und
// die laufenden Schleifen. Fehlt eine Bank oder ein Platz, bleibt dieser Ton stumm (einmal ins Log).
#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "audio/mixer.h"
#include "audio/race_sounds.h"

namespace nfsu::audio {

class SfxPlayer {
public:
    // mixer muss den Spieler überleben.
    SfxPlayer(Mixer& mixer, BankPaths paths);
    ~SfxPlayer() { stop_loops(); }
    SfxPlayer(const SfxPlayer&) = delete;
    SfxPlayer& operator=(const SfxPlayer&) = delete;

    void execute(const std::vector<SoundCommand>& commands);
    void execute(const SoundCommand& command);
    void stop_loops();

    // Lädt Bank und Probe, nullptr wenn es sie nicht gibt.
    std::shared_ptr<const PcmSound> sample(SampleRef ref);

private:
    Mixer& mixer_;
    BankPaths paths_;
    std::array<std::unique_ptr<SoundBank>, kBankCount> banks_;
    std::map<int, std::shared_ptr<const PcmSound>> samples_;  // Bank * 256 + Platz; nullptr = gibt es nicht
    std::array<std::shared_ptr<Voice>, kLoopChannels> loops_;
};

}  // namespace nfsu::audio
