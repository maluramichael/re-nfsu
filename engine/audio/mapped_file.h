#pragma once
// Nur lesend in den Speicher eingeblendete Datei (CreateFileMapping/MapViewOfFile, gibt es seit NT 3.1).
// Für die großen Stromdateien (STRM_Music_UG0_MB.ast 133 MB): gelesen wird nur, was berührt wird.
#include <string>

#include "core/bytes.h"

namespace nfsu::audio {

class MappedFile {
public:
    // Wirft std::runtime_error mit Pfad und Windows-Fehlercode.
    explicit MappedFile(const std::string& path);
    ~MappedFile();
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    ByteView view() const { return {data_, size_}; }
    const std::string& path() const { return path_; }

private:
    std::string path_;
    void* file_ = nullptr;     // HANDLE
    void* mapping_ = nullptr;  // HANDLE
    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
};

}  // namespace nfsu::audio
