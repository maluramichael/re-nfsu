// audio/wav.h: PCM header layout and validation of channels, samples and size overflows.
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "audio/wav.h"
#include "check.h"
#include "core/file.h"
#include "temp_folder.h"

namespace nfsu::test {
namespace {

struct WavInput {
    uint32_t rate;
    int channels;
    const int16_t* samples;
    size_t frames;
};

bool wav_throws(const std::string& path, const WavInput& in) {
    try {
        nfsu::audio::write_wav(path, in.rate, in.channels, in.samples, in.frames);
    } catch (const std::runtime_error&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

uint16_t read_u16(const std::vector<uint8_t>& bytes, size_t at) {
    return static_cast<uint16_t>(bytes[at] | (uint16_t(bytes[at + 1]) << 8));
}

uint32_t read_u32(const std::vector<uint8_t>& bytes, size_t at) {
    return uint32_t(bytes[at]) | (uint32_t(bytes[at + 1]) << 8) | (uint32_t(bytes[at + 2]) << 16) |
           (uint32_t(bytes[at + 3]) << 24);
}

}  // namespace

NFSU_TEST(audio_wav_headers_and_validation) {
    const TempFolder dir("nfsu_test_wav");
    const std::string empty_path = dir.file("empty.wav");
    nfsu::audio::write_wav(empty_path, 44100, 2, nullptr, 0);
    const std::vector<uint8_t> empty = nfsu::read_file(empty_path);
    check(empty.size() == 44, "WAV with zero frames has a 44-byte header");
    check(std::string(empty.begin(), empty.begin() + 4) == "RIFF" &&
              std::string(empty.begin() + 8, empty.begin() + 12) == "WAVE",
          "WAV RIFF/WAVE signature");
    check(read_u32(empty, 4) == 36 && read_u32(empty, 40) == 0, "WAV zero data sizes");
    check(read_u16(empty, 22) == 2 && read_u32(empty, 24) == 44100 && read_u32(empty, 28) == 176400 &&
              read_u16(empty, 32) == 4,
          "WAV format fields for stereo 44.1 kHz");

    const int16_t samples[4] = {1, -1, 2, -2};
    const std::string tone_path = dir.file("tone.wav");
    nfsu::audio::write_wav(tone_path, 8000, 2, samples, 2);
    const std::vector<uint8_t> tone = nfsu::read_file(tone_path);
    check(tone.size() == 52 && read_u32(tone, 4) == 44 && read_u32(tone, 40) == 8,
          "WAV data size matches frames and channels");

    check(wav_throws(dir.file("bad0.wav"), {44100, 0, samples, 1}), "WAV rejects zero channels");
    check(wav_throws(dir.file("badneg.wav"), {44100, -1, samples, 1}), "WAV rejects negative channels");
    check(wav_throws(dir.file("badmany.wav"), {44100, 0x8000, samples, 1}), "WAV rejects channels beyond block align");
    check(wav_throws(dir.file("null.wav"), {44100, 2, nullptr, 1}), "WAV rejects null samples with frames");
    check(wav_throws(dir.file("hugeframes.wav"), {44100, 2, samples, (std::numeric_limits<size_t>::max)()}),
          "WAV rejects overflowing frame count");
    check(wav_throws(dir.file("hugerate.wav"), {(std::numeric_limits<uint32_t>::max)(), 2, samples, 1}),
          "WAV rejects overflowing byte rate");
    check(wav_throws(dir.file("missing/out.wav"), {44100, 2, samples, 1}), "WAV write failure throws");
    check(!nfsu::file_exists(dir.file("bad0.wav")), "WAV validation failure creates no file");
}

}  // namespace nfsu::test
