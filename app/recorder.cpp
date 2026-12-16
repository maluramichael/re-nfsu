#include "recorder.h"

#include <stdexcept>

#include "core/log.h"

namespace nfsu::app {

Recorder::Recorder(const std::string& path, audio::Mixer& mixer) : path_(path), mixer_(mixer) {
    re::VideoFormat format;
    format.width = kWidth;
    format.height = kHeight;
    format.fps = kFps;
    format.audio_rate = int(mixer.rate());
    if (!video_.open(path, format)) throw std::runtime_error("Aufnahme: " + video_.error());
    log_line("Aufnahme: %s, %dx%d bei %d Bildern je Sekunde", path.c_str(), kWidth, kHeight, kFps);
}

void Recorder::frame(Device& device) {
    if (failed_) return;
    const size_t due = video_.samples_due();
    samples_.resize(due * 2);
    mixer_.render(samples_.data(), due);
    if (!device.read_back_buffer(pixels_) || pixels_.size() != size_t(kWidth) * kHeight * 4) {
        failed_ = true;
        log_line("Aufnahme: Bild aus dem Backbuffer ließ sich nicht lesen, die Aufnahme ist unvollständig");
    } else if (!video_.frame(pixels_.data(), pixels_.size(), samples_.data())) {
        failed_ = true;
        log_line("Aufnahme: %s, die Aufnahme ist unvollständig", video_.error().c_str());
    }
}

bool Recorder::finish() {
    if (!video_.finish() || failed_) {
        log_line("Aufnahme: fehlgeschlagen (%s), Zwischendateien bleiben neben %s", video_.error().c_str(),
                 path_.c_str());
        return false;
    }
    log_line("Aufnahme: %s fertig", path_.c_str());
    return true;
}

}  // namespace nfsu::app
