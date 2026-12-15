#include "recorder.h"

#include <stdexcept>

#include "core/file.h"
#include "core/log.h"

namespace nfsu::app {
Recorder::Recorder(std::string path, audio::Mixer& mixer)
    : path_(std::move(path)), video_path_(path_ + ".video.mp4"), audio_path_(path_ + ".pcm"), mixer_(mixer) {
    samples_.resize(size_t(mixer_.rate() / kFps) * 2);
    audio_.reset(std::fopen(audio_path_.c_str(), "wb"));
    if (!audio_) throw std::runtime_error("Aufnahme: kann " + audio_path_ + " nicht anlegen");
    const std::string size = std::to_string(kWidth) + "x" + std::to_string(kHeight);
    const bool started = pipe_.start("-f rawvideo -pix_fmt bgra -s " + size + " -r " + std::to_string(kFps) +
                              " -i - -vf scale=out_color_matrix=bt709,setparams=colorspace=bt709:color_primaries=bt709:"
                              "color_trc=bt709 -c:v libx264 -preset veryfast -crf 18 -pix_fmt yuv420p \"" +
                              video_path_ + "\"");
    if (!started) throw std::runtime_error("Aufnahme: ffmpeg startet nicht (liegt es im PATH?)");
    log_line("Aufnahme: %s, %s bei %d Bildern je Sekunde", path_.c_str(), size.c_str(), kFps);
}

Recorder::~Recorder() {
    close_video();
}

void Recorder::frame(Device& device) {
    if (failed_ || !pipe_.is_open()) return;
    mixer_.render(samples_.data(), samples_.size() / 2);
    const char* broken = nullptr;
    if (std::fwrite(samples_.data(), 2, samples_.size(), audio_.get()) != samples_.size())
        broken = "Ton in die Datei";
    else if (!device.read_back_buffer(pixels_) || pixels_.size() != size_t(kWidth) * kHeight * 4)
        broken = "Bild aus dem Backbuffer";
    else if (!pipe_.write(pixels_.data(), pixels_.size()))
        broken = "Bild an ffmpeg";
    if (broken) {
        failed_ = true;
        log_line("Aufnahme: %s ließ sich nicht schreiben, die Aufnahme ist unvollständig", broken);
    }
}

void Recorder::close_video() {
    if (!pipe_.close()) failed_ = true;
}

bool Recorder::finish() {
    close_video();
    audio_.reset();
    const bool muxed =
        VideoPipe::run_and_wait("-i \"" + video_path_ + "\" -f s16le -ar " + std::to_string(mixer_.rate()) +
                                " -ac 2 -i \"" + audio_path_ + "\" -c:v copy -c:a aac -b:a 192k -movflags +faststart \"" +
                                path_ + "\"");
    if (!muxed || failed_) {
        log_line("Aufnahme: fehlgeschlagen, Zwischendateien bleiben neben %s", path_.c_str());
        return false;
    }
    remove_file(video_path_);
    remove_file(audio_path_);
    log_line("Aufnahme: %s fertig", path_.c_str());
    return true;
}

}  // namespace nfsu::app
