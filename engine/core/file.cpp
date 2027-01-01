// Plattformneutraler Teil von core/file.h. Der Rest steht in file_win32.cpp bzw. file_posix.cpp.
#include <cstdio>
#include <memory>
#include <optional>
#include <stdexcept>

#include "core/file.h"

#include <cstring>
#include "core/file_internal.h"

namespace nfsu {
namespace {

using FilePtr = std::unique_ptr<std::FILE, int (*)(std::FILE*)>;

FilePtr open_read(const std::string& path) {
    return FilePtr(detail::open_stream(path, detail::StreamMode::Read), &std::fclose);
}

FilePtr open_write(const std::string& path) {
    return FilePtr(detail::open_stream(path, detail::StreamMode::Write), &std::fclose);
}

// Closes and reports the result: buffered data reaches the disk only here.
bool close_file(FilePtr& file) {
    return file.get_deleter()(file.release()) == 0;
}

std::optional<uint64_t> stream_size(std::FILE* file) {
    if (!detail::seek_file(file, 0, detail::SeekOrigin::End)) return std::nullopt;
    return detail::tell_file(file);
}

}  // namespace

std::vector<uint8_t> read_file(const std::string& path) {
    const FilePtr f = open_read(path);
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
    const FilePtr f = open_read(path);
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
    const FilePtr f = open_read(path);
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

FileWriter::FileWriter(const std::string& path) : file_(open_write(path)) {}

bool FileWriter::write(const void* data, size_t size) {
    if (!is_open()) return false;
    if (size == 0) return true;
    if (!data) return false;
    return std::fwrite(data, 1, size, file_.get()) == size;
}

bool FileWriter::flush() {
    return is_open() && std::fflush(file_.get()) == 0;
}

bool FileWriter::close() {
    return !is_open() || close_file(file_);
}

bool write_file(const std::string& path, const void* data, size_t size) {
    if (size > 0 && !data) return false;
    FilePtr f = open_write(path);
    if (!f) return false;
    if (size > 0 && std::fwrite(data, 1, size, f.get()) != size) return false;
    return close_file(f);
}

bool write_text_file(const std::string& path, const std::string& text) {
    return write_file(path, text.data(), text.size());
}

bool write_bmp(const std::string& path, uint32_t width, uint32_t height, const std::vector<uint8_t>& bgra) {
    const uint32_t row = (width * 3 + 3) & ~3u;
    if (bgra.size() != size_t(width) * height * 4) return false;
    std::vector<uint8_t> bmp(54 + size_t(row) * height);
    auto put32 = [&](size_t at, uint32_t v) { std::memcpy(&bmp[at], &v, 4); };
    bmp[0] = 'B';
    bmp[1] = 'M';
    put32(2, uint32_t(bmp.size()));
    put32(10, 54);
    put32(14, 40);
    put32(18, width);
    put32(22, height);
    bmp[26] = 1;
    bmp[28] = 24;
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t* src = &bgra[size_t(y) * width * 4];
        uint8_t* dst = &bmp[54 + size_t(height - 1 - y) * row];
        for (uint32_t x = 0; x < width; ++x) std::memcpy(dst + x * 3, src + x * 4, 3);
    }
    return write_file(path, bmp.data(), bmp.size());
}

}  // namespace nfsu
