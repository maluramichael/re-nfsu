#pragma once
// -showcase-record <datei.mp4>: der Autopilot-Lauf als Video. Bild aus dem Bildpuffer, Ton aus dem eigenen Mischer,
// beides je Simulationsschritt: unabhängig davon, wie schnell der Rechner ist, ohne Bildschirm und ohne Tongerät.
// ffmpeg, Pipe, Zwischendateien und Zusammenfügen stecken in re::VideoRecorder (anvil, re/video_recorder.h); hier
// bleiben Bild aus dem Direct3D-Gerät und Ton aus dem Mischer. ffmpeg muss im PATH liegen.
#include <cstdint>
#include <string>
#include <vector>

#include "audio/mixer.h"
#include "gfx/device.h"
#include "re/video_recorder.h"

namespace nfsu::app {

class Recorder {
public:
    static constexpr int kWidth = 1920, kHeight = 1080, kFps = 60;

    // Wirft std::runtime_error, wenn ffmpeg nicht startet oder die Tondatei nicht angelegt werden kann.
    Recorder(const std::string& path, audio::Mixer& mixer);

    // Ein Bild nach Device::end_frame(false) und der Ton dazu (1/kFps s).
    void frame(Device& device);
    // Bild und Ton zu path zusammenfügen. false bei Fehler, die Zwischendateien bleiben dann liegen.
    bool finish();

private:
    std::string path_;
    audio::Mixer& mixer_;
    re::VideoRecorder video_;
    std::vector<uint8_t> pixels_;
    std::vector<int16_t> samples_;
    bool failed_ = false;
};

}  // namespace nfsu::app
