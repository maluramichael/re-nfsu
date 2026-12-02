#include "audio/wav.h"

#include <cstdio>
#include <memory>
#include <stdexcept>

namespace nfsu::audio {
namespace {

void put_u32(std::FILE* f, uint32_t v) {
    const uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
    std::fwrite(b, 1, 4, f);
}
void put_u16(std::FILE* f, uint16_t v) {
    const uint8_t b[2] = {uint8_t(v), uint8_t(v >> 8)};
    std::fwrite(b, 1, 2, f);
}

}  // namespace

void write_wav(const std::string& path, uint32_t rate, int channels, const int16_t* samples, size_t frames) {
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> f(std::fopen(path.c_str(), "wb"), &std::fclose);
    if (!f) throw std::runtime_error("WAV nicht schreibbar: " + path);
    const uint32_t data_bytes = static_cast<uint32_t>(frames * channels * 2);
    std::fwrite("RIFF", 1, 4, f.get());
    put_u32(f.get(), 36 + data_bytes);
    std::fwrite("WAVEfmt ", 1, 8, f.get());
    put_u32(f.get(), 16);
    put_u16(f.get(), 1);  // PCM
    put_u16(f.get(), static_cast<uint16_t>(channels));
    put_u32(f.get(), rate);
    put_u32(f.get(), rate * channels * 2);
    put_u16(f.get(), static_cast<uint16_t>(channels * 2));
    put_u16(f.get(), 16);
    std::fwrite("data", 1, 4, f.get());
    put_u32(f.get(), data_bytes);
    // Proben liegen little-endian im Speicher (x86), wie WAV es verlangt.
    if (std::fwrite(samples, 2, frames * channels, f.get()) != frames * channels)
        throw std::runtime_error("WAV unvollständig geschrieben: " + path);
}

}  // namespace nfsu::audio
