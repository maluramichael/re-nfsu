#pragma once
// RIFF-WAVE-Schreiber (16 Bit PCM) für Proben und Mitschnitte, etwa zum Anhören dekodierter Ströme.
#include <cstddef>
#include <cstdint>
#include <string>

namespace nfsu::audio {

// Schreibt `frames` Zeitpunkte mit `channels` verschränkten Kanälen. Wirft std::runtime_error.
void write_wav(const std::string& path, uint32_t rate, int channels, const int16_t* samples, size_t frames);

}  // namespace nfsu::audio
