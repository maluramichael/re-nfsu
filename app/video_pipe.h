#pragma once
// Prozess ffmpeg ohne Fenster: Videobilder über eine Pipe hineinschreiben (recorder.cpp), oder einen Aufruf abwarten.
// Je Plattform in video_pipe_win32.cpp und video_pipe_posix.cpp.
#include <cstddef>
#include <string>

namespace nfsu::app {

class VideoPipe {
public:
    VideoPipe() = default;
    ~VideoPipe();
    VideoPipe(const VideoPipe&) = delete;
    VideoPipe& operator=(const VideoPipe&) = delete;
    VideoPipe(VideoPipe&&) = delete;
    VideoPipe& operator=(VideoPipe&&) = delete;

    // Startet "ffmpeg -y -loglevel error <args>", das von der Pipe liest. false, wenn ffmpeg nicht startet.
    bool start(const std::string& args);
    bool is_open() const;
    // Schreibt alles oder meldet false.
    bool write(const void* data, size_t bytes);
    // Schließt die Pipe und wartet auf ffmpeg. true bei Exit-Code 0.
    bool close();

    // Startet "ffmpeg -y -loglevel error <args>" ohne Pipe und wartet. true bei Exit-Code 0.
    static bool run_and_wait(const std::string& args);

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

}  // namespace nfsu::app
