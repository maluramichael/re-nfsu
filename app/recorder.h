#pragma once
// -showcase-record <datei.mp4>: der Autopilot-Lauf als Video. Bild aus dem Bildpuffer an ffmpeg (Pipe), Ton aus dem
// eigenen Mischer, beides je Simulationsschritt: unabhängig davon, wie schnell der Rechner ist, ohne Bildschirm und
// ohne Tongerät. ffmpeg muss im PATH liegen.
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "audio/mixer.h"
#include "gfx/device.h"

namespace nfsu::app {

class Recorder {
public:
    static constexpr int kWidth = 1920, kHeight = 1080, kFps = 60;

    // Wirft std::runtime_error, wenn ffmpeg nicht startet oder die Tondatei nicht angelegt werden kann.
    Recorder(std::string path, audio::Mixer& mixer);
    ~Recorder();
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;
    Recorder(Recorder&&) = delete;
    Recorder& operator=(Recorder&&) = delete;

    // Ein Bild nach Device::end_frame(false) und der Ton dazu (1/kFps s).
    void frame(Device& device);
    // Bild und Ton zu path zusammenfügen. false bei Fehler, die Zwischendateien bleiben dann liegen.
    bool finish();

private:
    void close_video();

    std::string path_, video_path_, audio_path_;
    audio::Mixer& mixer_;
    HANDLE pipe_ = nullptr, process_ = nullptr;
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> audio_{nullptr, &std::fclose};
    std::vector<uint8_t> pixels_;
    std::vector<int16_t> samples_;
    bool failed_ = false;
};

}  // namespace nfsu::app
