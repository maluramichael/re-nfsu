// Plattformneutraler Teil von core/file.h. Der Rest steht in file_win32.cpp bzw. file_posix.cpp.
#include <cstdio>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

#include "core/file.h"
#include "core/file_internal.h"

namespace nfsu {
namespace {

using FilePtr = std::unique_ptr<std::FILE, int (*)(std::FILE*)>;

FilePtr open_read(const std::string& path) {
    return FilePtr(std::fopen(native_path(path).c_str(), "rb"), &std::fclose);
}

FilePtr open_write(const std::string& path) {
    return FilePtr(std::fopen(native_path(path).c_str(), "wb"), &std::fclose);
}

std::optional<uint64_t> stream_size(std::FILE* file) {
    if (!detail::seek_file(file, 0, detail::SeekOrigin::End)) return std::nullopt;
    return detail::tell_file(file);
}

}  // namespace

std::vector<uint8_t> read_file(const std::string& path) {
    FilePtr f = open_read(path);
    if (!f) throw std::runtime_error("Datei nicht lesbar: " + path);
    const std::optional<uint64_t> size = stream_size(f.get());
    if (!size) throw std::runtime_error("Dateigröße unbekannt: " + path);
    if (*size > std::vector<uint8_t>().max_size()) throw std::runtime_error("File too large: " + path);
    if (!detail::seek_file(f.get(), 0, detail::SeekOrigin::Begin))
        throw std::runtime_error("Datei nicht lesbar: " + path);
    std::vector<uint8_t> data(static_cast<size_t>(*size));
    if (!data.empty() && std::fread(data.data(), 1, data.size(), f.get()) != data.size())
        throw std::runtime_error("Datei unvollständig gelesen: " + path);
    return data;
}

std::vector<uint8_t> read_file_range(const std::string& path, uint64_t offset, size_t size) {
    FilePtr f = open_read(path);
    if (!f) throw std::runtime_error("Datei nicht lesbar: " + path);
    const std::string message = path + ": block at offset " + std::to_string(offset) + " (" + std::to_string(size) +
                                " bytes) extends past end of file";
    const std::optional<uint64_t> file_length = stream_size(f.get());
    if (!file_length || offset > *file_length || static_cast<uint64_t>(size) > *file_length - offset)
        throw std::runtime_error(message);
    if (size > std::vector<uint8_t>().max_size()) throw std::runtime_error(message);
    if (!detail::seek_file(f.get(), offset, detail::SeekOrigin::Begin)) throw std::runtime_error(message);
    std::vector<uint8_t> data(size);
    if (size > 0 && std::fread(data.data(), 1, size, f.get()) != size) throw std::runtime_error(message);
    return data;
}

std::optional<std::string> read_text_file(const std::string& path) {
    FilePtr f = open_read(path);
    if (!f) return std::nullopt;
    std::string text;
    char buf[16384];
    for (;;) {
        const size_t n = std::fread(buf, 1, sizeof(buf), f.get());
        text.append(buf, n);
        if (n < sizeof(buf)) {
            if (std::ferror(f.get())) return std::nullopt;
            break;
        }
    }
    return text;
}

struct FileWriter::Impl {
    std::FILE* file = nullptr;

    Impl() = default;
    explicit Impl(std::FILE* f) : file(f) {}
    ~Impl() {
        if (file) std::fclose(file);
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
};

FileWriter::FileWriter() = default;
FileWriter::FileWriter(const std::string& path)
    : impl_(std::make_unique<Impl>(std::fopen(native_path(path).c_str(), "wb"))) {}

FileWriter::~FileWriter() = default;
FileWriter::FileWriter(FileWriter&& other) noexcept = default;
FileWriter& FileWriter::operator=(FileWriter&& other) noexcept = default;

bool FileWriter::is_open() const {
    return impl_ && impl_->file != nullptr;
}

bool FileWriter::write(const void* data, size_t size) {
    if (!is_open()) return false;
    if (size == 0) return true;
    if (!data) return false;
    return std::fwrite(data, 1, size, impl_->file) == size;
}

bool FileWriter::flush() {
    return is_open() && std::fflush(impl_->file) == 0;
}

bool FileWriter::close() {
    if (!is_open()) return true;
    std::FILE* file = std::exchange(impl_->file, nullptr);
    return std::fclose(file) == 0;
}

bool write_file(const std::string& path, const void* data, size_t size) {
    if (size > 0 && !data) return false;
    FilePtr f = open_write(path);
    if (!f) return false;
    if (size > 0 && std::fwrite(data, 1, size, f.get()) != size) return false;
    return std::fclose(f.release()) == 0;
}

bool write_text_file(const std::string& path, const std::string& text) {
    return write_file(path, text.data(), text.size());
}

}  // namespace nfsu
