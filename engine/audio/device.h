#pragma once
// Tonausgabe über DirectSound 8 (dsound.dll, auf XP ab DirectX 8 vorhanden; device_dsound.cpp), auf dem Mac und unter
// Linux über SDL2 (device_sdl.cpp, anvil::sdl::AudioOutput).
// Ein Ringpuffer von 500 ms wie beim Spiel (Strompuffer 0x714070, Caliko06 sound.md Abschnitt 4);
// ein eigener Faden füllt ihn alle 10 ms aus dem Mischer, rund 100 ms vor dem Abspielzeiger.
#include <atomic>
#include <cstdint>
#include <memory>

#include "audio/mixer.h"
#include "platform/os.h"

#ifdef _WIN32
struct IDirectSound8;
struct IDirectSoundBuffer;
#else
namespace re::sdl {
class AudioOutput;
}
#endif

namespace nfsu::audio {

class AudioDevice {
public:
    // Öffnet das Standardgerät. `window` ist das Fenster, dessen Fokus DirectSound beachtet
    // (der Puffer spielt mit DSBCAPS_GLOBALFOCUS auch ohne Fokus weiter). Wirft std::runtime_error mit
    // dem DirectSound-Fehler, wenn kein Gerät da ist.
    explicit AudioDevice(HWND window, uint32_t rate = 44100);
    ~AudioDevice();
    AudioDevice(const AudioDevice&) = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;

    Mixer& mixer() { return mixer_; }

    // Für Diagnose und Tests.
    uint64_t frames_written() const { return frames_written_; }
    uint32_t underruns() const { return underruns_; }
    bool failed() const { return failed_; }

private:
    Mixer mixer_;
    std::atomic<uint64_t> frames_written_{0};
    std::atomic<uint32_t> underruns_{0};
    std::atomic<bool> failed_{false};
#ifdef _WIN32
    static unsigned __stdcall thread_main(void* self);
    void run();
    void service();
    void fill(uint32_t offset, uint32_t bytes);

    IDirectSound8* ds_ = nullptr;
    IDirectSoundBuffer* primary_ = nullptr;
    IDirectSoundBuffer* buffer_ = nullptr;
    uint32_t buffer_bytes_ = 0;
    uint32_t ahead_bytes_ = 0;
    uint32_t write_pos_ = 0;
    HANDLE stop_event_ = nullptr;
    HANDLE thread_ = nullptr;
#else
    std::unique_ptr<re::sdl::AudioOutput> output_;
#endif
};

// Wie der Konstruktor, aber ohne Ausnahme: nullptr, wenn kein Tongerät da ist (Meldung ins Log).
std::unique_ptr<AudioDevice> try_open_audio(HWND window);

}  // namespace nfsu::audio
