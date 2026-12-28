// POSIX-Teil von audio/mapped_file.h (macOS, Linux): mmap statt CreateFileMapping. Gegenstück: mapped_file_win32.cpp.
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>

#include "audio/mapped_file.h"
#include "core/file.h"

namespace nfsu::audio {
namespace {

[[noreturn]] void fail(const std::string& what, const std::string& path) {
    throw std::runtime_error(what + " (Fehler " + std::to_string(errno) + ", " + std::strerror(errno) + "): " + path);
}

}  // namespace

MappedFile::MappedFile(const Utf8Path& path) : MappedFile(path.text) {}

MappedFile::MappedFile(const std::string& path) : path_(path) {
    const int fd = ::open(native_path(path).c_str(), O_RDONLY);
    if (fd < 0) fail("Datei nicht lesbar", path);
    struct stat st;
    if (::fstat(fd, &st) != 0) {
        ::close(fd);
        fail("Dateigröße unbekannt", path);
    }
    if (st.st_size > 0x7fffffff) {
        ::close(fd);
        throw std::runtime_error("Datei zu groß zum Einblenden: " + path);
    }
    size_ = static_cast<size_t>(st.st_size);
    if (size_ > 0) {  // leere Datei: leere Sicht, keine Einblendung möglich
        void* p = ::mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd, 0);
        if (p == MAP_FAILED) {
            ::close(fd);
            fail("Datei nicht einblendbar", path);
        }
        data_ = static_cast<const uint8_t*>(p);
    }
    ::close(fd);  // die Einblendung bleibt auch ohne offene Datei gültig
}

MappedFile::~MappedFile() {
    if (data_) ::munmap(const_cast<uint8_t*>(data_), size_);
}

}  // namespace nfsu::audio
