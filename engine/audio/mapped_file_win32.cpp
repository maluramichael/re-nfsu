#include "audio/mapped_file.h"

#include <windows.h>

#include <stdexcept>

namespace nfsu::audio {
namespace {

[[noreturn]] void fail(const std::string& what, const std::string& path) {
    throw std::runtime_error(what + " (Windows-Fehler " + std::to_string(GetLastError()) + "): " + path);
}

}  // namespace

MappedFile::MappedFile(const std::string& path) : path_(path) {
    map(CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
}

MappedFile::MappedFile(const Utf8Path& path) : path_(path.text) {
    std::wstring wide(path_.size(), L'\0');  // never more units than bytes
    wide.resize(
        size_t(MultiByteToWideChar(CP_UTF8, 0, path_.data(), int(path_.size()), wide.data(), int(wide.size()))));
    map(CreateFileW(wide.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
}

void MappedFile::map(void* f) {
    const std::string& path = path_;
    if (f == INVALID_HANDLE_VALUE) fail("Datei nicht lesbar", path);
    file_ = f;
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(f, &size)) {
        CloseHandle(f);
        fail("Dateigröße unbekannt", path);
    }
    if (size.QuadPart > 0x7fffffff) {
        CloseHandle(f);
        throw std::runtime_error("Datei zu groß zum Einblenden: " + path);
    }
    size_ = static_cast<size_t>(size.QuadPart);
    if (size_ == 0) return;  // leere Datei: leere Sicht, keine Einblendung möglich
    mapping_ = CreateFileMappingA(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping_) {
        CloseHandle(f);
        fail("Datei nicht einblendbar", path);
    }
    data_ = static_cast<const uint8_t*>(MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0));
    if (!data_) {
        CloseHandle(mapping_);
        CloseHandle(f);
        fail("Datei nicht einblendbar", path);
    }
}

MappedFile::~MappedFile() {
    if (data_) UnmapViewOfFile(data_);
    if (mapping_) CloseHandle(mapping_);
    if (file_) CloseHandle(file_);
}

}  // namespace nfsu::audio
