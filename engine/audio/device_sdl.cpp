// SDL-Gegenstück zu device_dsound.cpp (macOS, Linux): der Mischer läuft im Rückruf des SDL-Tongeräts
// (anvil re::sdl::AudioOutput). Ohne Tongerät und im Hintergrundmodus (NFSU_BACKGROUND) läuft er still im Takt der
// Uhr weiter, damit Klänge enden und die Zeiten stimmen.
#include <cstdint>

#include "audio/device.h"
#include "core/log.h"
#include "re/sdl/audio_output.h"

namespace nfsu::audio {

AudioDevice::AudioDevice(HWND /*window*/, uint32_t rate) : mixer_(rate) {
    output_ = std::make_unique<re::sdl::AudioOutput>(
        rate,
        [this](int16_t* frames, size_t count) {
            mixer_.render(frames, count);
            frames_written_ += count;
        },
        "NFSU_BACKGROUND");
    log_line("Ton: SDL %u Hz 16 Bit Stereo, %s", rate,
             output_->has_output() ? "Ausgabe offen" : "ohne Ausgabegerät (still)");
}

AudioDevice::~AudioDevice() = default;

std::unique_ptr<AudioDevice> try_open_audio(HWND window) {
    try {
        return std::make_unique<AudioDevice>(window);
    } catch (const std::exception& e) {
        log_line("Ton aus: %s", e.what());
        return nullptr;
    }
}

}  // namespace nfsu::audio
