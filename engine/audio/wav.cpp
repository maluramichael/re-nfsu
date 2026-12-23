#include "audio/wav.h"

#include <limits>
#include <stdexcept>
#include <vector>

#include "core/file.h"

namespace nfsu::audio {
namespace {

void put_u32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(uint8_t(v));
    out.push_back(uint8_t(v >> 8));
    out.push_back(uint8_t(v >> 16));
    out.push_back(uint8_t(v >> 24));
}
void put_u16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(uint8_t(v));
    out.push_back(uint8_t(v >> 8));
}

}  // namespace

void write_wav(const std::string& path, uint32_t rate, int channels, const int16_t* samples, size_t frames) {
    if (channels <= 0 || channels > 0x7fff) throw std::runtime_error("WAV with invalid channel count: " + path);
    if (frames > 0 && !samples) throw std::runtime_error("WAV without samples: " + path);
    const uint64_t bytes_per_frame = static_cast<uint64_t>(channels) * 2;
    const uint64_t max_data_bytes = static_cast<uint64_t>(std::numeric_limits<uint32_t>::max()) - 36;
    if (static_cast<uint64_t>(frames) > max_data_bytes / bytes_per_frame)
        throw std::runtime_error("WAV too large: " + path);
    const uint64_t data_bytes = static_cast<uint64_t>(frames) * bytes_per_frame;
    const uint64_t byte_rate = static_cast<uint64_t>(rate) * bytes_per_frame;
    if (byte_rate > std::numeric_limits<uint32_t>::max()) throw std::runtime_error("WAV too large: " + path);
    if (data_bytes > static_cast<uint64_t>(std::numeric_limits<size_t>::max()) - 44)
        throw std::runtime_error("WAV too large: " + path);

    std::vector<uint8_t> out;
    out.reserve(static_cast<size_t>(data_bytes) + 44);
    const auto put = [&](const char* s, size_t n) { out.insert(out.end(), s, s + n); };
    put("RIFF", 4);
    put_u32(out, static_cast<uint32_t>(36 + data_bytes));
    put("WAVEfmt ", 8);
    put_u32(out, 16);
    put_u16(out, 1);  // PCM
    put_u16(out, static_cast<uint16_t>(channels));
    put_u32(out, rate);
    put_u32(out, static_cast<uint32_t>(byte_rate));
    put_u16(out, static_cast<uint16_t>(bytes_per_frame));
    put_u16(out, 16);
    put("data", 4);
    put_u32(out, static_cast<uint32_t>(data_bytes));
    if (data_bytes > 0) {
        // WAV samples are little-endian; this assumes a little-endian host (x86, arm64), same as before.
        const auto* raw = reinterpret_cast<const uint8_t*>(samples);
        out.insert(out.end(), raw, raw + data_bytes);
    }
    if (!write_file(path, out.data(), out.size())) throw std::runtime_error("WAV nicht schreibbar: " + path);
}

}  // namespace nfsu::audio
