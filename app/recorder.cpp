#include "recorder.h"

#include <stdexcept>

#include "core/log.h"

namespace nfsu::app {
namespace {

// Startet "ffmpeg <args>" ohne Konsole. Mit `input` liest ffmpeg von der Pipe, deren Schreibende dort landet.
// _popen geht in Fensterprogrammen nicht zuverlässig, deshalb CreateProcess.
HANDLE run_ffmpeg(const std::string& args, HANDLE* input) {
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    HANDLE read = nullptr;
    if (input) {
        SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
        if (!CreatePipe(&read, input, &inherit, 1 << 22)) return nullptr;
        SetHandleInformation(*input, HANDLE_FLAG_INHERIT, 0);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = read;
    }
    std::string command = "ffmpeg -y -loglevel error " + args;
    PROCESS_INFORMATION pi = {};
    const BOOL ok = CreateProcessA(nullptr, command.data(), nullptr, nullptr, input != nullptr, CREATE_NO_WINDOW,
                                   nullptr, nullptr, &si, &pi);
    if (read) CloseHandle(read);
    if (!ok) return nullptr;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

bool wait_ok(HANDLE process) {
    DWORD code = 1;
    WaitForSingleObject(process, INFINITE);
    GetExitCodeProcess(process, &code);
    CloseHandle(process);
    return code == 0;
}

}  // namespace

Recorder::Recorder(std::string path, audio::Mixer& mixer)
    : path_(std::move(path)), video_path_(path_ + ".video.mp4"), audio_path_(path_ + ".pcm"), mixer_(mixer) {
    samples_.resize(size_t(mixer_.rate() / kFps) * 2);
    std::FILE* file = nullptr;
    if (fopen_s(&file, audio_path_.c_str(), "wb") == 0) audio_.reset(file);
    if (!audio_) throw std::runtime_error("Aufnahme: kann " + audio_path_ + " nicht anlegen");
    const std::string size = std::to_string(kWidth) + "x" + std::to_string(kHeight);
    process_ = run_ffmpeg("-f rawvideo -pix_fmt bgra -s " + size + " -r " + std::to_string(kFps) +
                              " -i - -vf scale=out_color_matrix=bt709,setparams=colorspace=bt709:color_primaries=bt709:"
                              "color_trc=bt709 -c:v libx264 -preset veryfast -crf 18 -pix_fmt yuv420p \"" +
                              video_path_ + "\"",
                          &pipe_);
    if (!process_) throw std::runtime_error("Aufnahme: ffmpeg startet nicht (liegt es im PATH?)");
    log_line("Aufnahme: %s, %s bei %d Bildern je Sekunde", path_.c_str(), size.c_str(), kFps);
}

Recorder::~Recorder() {
    close_video();
}

void Recorder::frame(Device& device) {
    if (failed_ || !pipe_) return;
    mixer_.render(samples_.data(), samples_.size() / 2);
    DWORD written = 0;
    const char* broken = nullptr;
    if (std::fwrite(samples_.data(), 2, samples_.size(), audio_.get()) != samples_.size())
        broken = "Ton in die Datei";
    else if (!device.read_back_buffer(pixels_) || pixels_.size() != size_t(kWidth) * kHeight * 4)
        broken = "Bild aus dem Backbuffer";
    else if (!WriteFile(pipe_, pixels_.data(), DWORD(pixels_.size()), &written, nullptr) || written != pixels_.size())
        broken = "Bild an ffmpeg";
    if (broken) {
        failed_ = true;
        log_line("Aufnahme: %s ließ sich nicht schreiben (Fehler %lu), die Aufnahme ist unvollständig", broken,
                 GetLastError());
    }
}

void Recorder::close_video() {
    if (pipe_) CloseHandle(pipe_);
    pipe_ = nullptr;
    if (process_ && !wait_ok(process_)) failed_ = true;
    process_ = nullptr;
}

bool Recorder::finish() {
    close_video();
    audio_.reset();
    const HANDLE mux =
        run_ffmpeg("-i \"" + video_path_ + "\" -f s16le -ar " + std::to_string(mixer_.rate()) + " -ac 2 -i \"" +
                       audio_path_ + "\" -c:v copy -c:a aac -b:a 192k -movflags +faststart \"" + path_ + "\"",
                   nullptr);
    if (!mux || !wait_ok(mux) || failed_) {
        log_line("Aufnahme: fehlgeschlagen, Zwischendateien bleiben neben %s", path_.c_str());
        return false;
    }
    DeleteFileA(video_path_.c_str());
    DeleteFileA(audio_path_.c_str());
    log_line("Aufnahme: %s fertig", path_.c_str());
    return true;
}

}  // namespace nfsu::app
