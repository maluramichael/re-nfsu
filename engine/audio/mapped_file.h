#pragma once
// Nur lesend in den Speicher eingeblendete Datei (Windows: CreateFileMapping/MapViewOfFile seit NT 3.1, sonst mmap).
// Für die großen Stromdateien (STRM_Music_UG0_MB.ast 133 MB): gelesen wird nur, was berührt wird.
#include <string>

#include "core/bytes.h"

namespace nfsu::audio {

// A path in UTF-8, for files with names outside the code page of Windows (list_directory_utf8 in core/file.h).
struct Utf8Path {
    std::string text;
};

class MappedFile {
public:
    // Wirft std::runtime_error mit Pfad und Fehlercode des Systems.
    explicit MappedFile(const std::string& path);
    explicit MappedFile(const Utf8Path& path);
    ~MappedFile();
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    ByteView view() const { return {data_, size_}; }
    const std::string& path() const { return path_; }

private:
    std::string path_;
#ifdef _WIN32
    void map(void* file);
    void* file_ = nullptr;     // HANDLE
    void* mapping_ = nullptr;  // HANDLE
#endif
    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
};

}  // namespace nfsu::audio
